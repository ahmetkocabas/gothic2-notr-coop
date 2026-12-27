namespace GOTHIC_ENGINE {
    // Travelling together: when one player goes to another world (Khorinis, Valley of Mines,
    // Jharkendar, Irdorath), everybody goes.
    //
    // The packets do not say which world they belong to and the host runs the NPCs only in its own
    // world, so a player alone in another world would see a frozen world and the others as ghosts
    // at the same coordinates. The hook on oCGame::ChangeLevel tells the others where we go
    // (LEVEL_CHANGE); they follow to the same start point, after their dialog if they are in one.
    // Each copy runs the scripts that populate the new world itself while it loads.
    //
    // Config "travelTogether" (default true).

    void StorySyncFlush();   // StorySync.cpp: sends changes not sent yet
    void NpcShareFlush();    // NpcShare.cpp: the same

    static bool LevelPending = false;
    static std::string LevelPendingName;
    static std::string LevelPendingStart;
    static bool LevelFollowing = false;     // the change now running was asked for by another player

    // "OLDWORLD\OLDWORLD.ZEN" and "OldWorld.zen" are the same world
    static std::string LevelKey(std::string name) {
        auto cut = name.find_last_of("\\/");
        if (cut != std::string::npos) {
            name = name.substr(cut + 1);
        }
        std::transform(name.begin(), name.end(), name.begin(), ::toupper);
        auto dot = name.find('.');
        return dot == std::string::npos ? name : name.substr(0, dot);
    }

    static std::string LevelCurrentKey() {
        return LevelKey(ogame->GetGameWorld()->GetWorldFilename().ToChar());
    }

    // The scripts mark a hero who talks as untouchable (AIV_INVINCIBLE) and take the mark away in
    // the first moments after the dialog. Travelling before that kept the mark: monsters ignored
    // that hero from then on.
    static int& LevelHeroUntouchable() {
        static int index = GetAivIndex("AIV_INVINCIBLE", 4);
        return player->aiscriptvars[index];
    }
    static long long LevelWaitSinceMs = 0;

#if ENGINE >= Engine_G2
    void __fastcall oCGame_ChangeLevel(oCGame*, void*, zSTRING const&, zSTRING const&);
    CInvoke<void(__thiscall*)(oCGame*, zSTRING const&, zSTRING const&)> Ivk_oCGame_ChangeLevel(0x006C7290, &oCGame_ChangeLevel);
    void __fastcall oCGame_ChangeLevel(oCGame* _this, void* vtable, zSTRING const& level, zSTRING const& start) {
        bool following = LevelFollowing;
        LevelFollowing = false;
        std::string levelName = zSTRING(level).ToChar();
        std::string startName = zSTRING(start).ToChar();
        if (!following && (ServerThread || ClientThread) && !IsCoopPaused && CoopConfig.value("travelTogether", true)
            && LevelKey(levelName) != LevelCurrentKey()) {
            // what changed in the last second would be lost: loading sets a new baseline
            StorySyncFlush();
            NpcShareFlush();
            json j;
            j["type"] = LEVEL_CHANGE;
            j["id"] = std::string(MyselfId.ToChar());
            j["level"] = levelName;
            j["start"] = startName;
            ReadyToSendJsons.enqueue(j);
            json t = j;
            t["event"] = "level_change_sent";
            WorldTestLog(t);
        }
        LevelPending = false;
        if (player) {
            LevelHeroUntouchable() = FALSE;
        }
        Ivk_oCGame_ChangeLevel(_this, level, start);
        WorldTestLog(json({ { "event", "level_changed" }, { "level", levelName }, { "start", startName }, { "following", following } }));
    }
#endif

    // Called on the main thread from ProcessCoopPacket for LEVEL_CHANGE packets of other players.
    void LevelShareApply(json& e) {
        if (!ogame || !CoopConfig.value("travelTogether", true)) {
            return;
        }
        LevelPendingName = e.value("level", std::string(""));
        LevelPendingStart = e.value("start", std::string(""));
        LevelPending = !LevelPendingName.empty() && LevelKey(LevelPendingName) != LevelCurrentKey();
        json t = e;
        t["event"] = "level_change_received";
        t["follow"] = LevelPending;
        WorldTestLog(t);
        if (LevelPending) {
            ChatLog("Another player travels to another region: you follow.");
        }
    }

    void LevelShareLoop() {
        if (!LevelPending || IsLoadingLevel || !player || !ogame || IsPlayerTalkingWithAnybody()) {
            LevelWaitSinceMs = 0;
            return;
        }
        // let the scripts finish the dialog properly (at most 3 s)
        if (LevelWaitSinceMs == 0) {
            LevelWaitSinceMs = CurrentMs;
        }
        if (LevelHeroUntouchable() && CurrentMs - LevelWaitSinceMs < 3000) {
            return;
        }
        LevelWaitSinceMs = 0;
        LevelPending = false;
        if (LevelKey(LevelPendingName) == LevelCurrentKey()) {
            return;
        }
        LevelFollowing = true;
        ogame->TriggerChangeLevel(zSTRING(LevelPendingName.c_str()), zSTRING(LevelPendingStart.c_str()));
    }

    // A loaded game replaces the world: an old request to follow no longer counts.
    void LevelShareReset() {
        LevelPending = false;
        LevelFollowing = false;
    }
}
