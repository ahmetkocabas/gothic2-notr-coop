namespace GOTHIC_ENGINE {
    // A player who has fallen can be helped up: another player stands next to the body, presses
    // revivePlayerKey (default F4) and stays close for "reviveSeconds" (default 5). The fallen
    // player gets up with half of its hit points. Everybody sees on the screen what to do.
    static string ReviveName = "";
    static long long ReviveStartTime = 0;
    static const float REVIVE_RANGE = 300;

    // our fallen hero gets up
    void HeroStandUp(int hp) {
        player->StopFaceAni("T_HURT");
        player->SetWeaponMode2(NPC_WEAPON_NONE);
        player->ResetPos(player->GetPositionWorld());
        player->SetAttribute(NPC_ATR_HITPOINTS, 1);
        player->SetAttribute(NPC_ATR_HITPOINTS, (std::max)(1, hp));
        if (parser->GetIndex("RX_MULT_REVIVEHERO") >= 0) {
            parser->CallFuncByName("RX_Mult_ReviveHero");
        }
    }

    static std::string ReviveKeyName() {
        auto key = CoopConfig.value("revivePlayerKey", std::string("KEY_F4"));
        return key.rfind("KEY_", 0) == 0 ? key.substr(4) : key;
    }

    static void ReviveDraw(const std::string& text) {
        auto font = screen->GetFontName();
        screen->SetFont(zSTRING("Font_Old_10_White_Hi.TGA"));
        screen->SetFontColor(GFX_WHITE);
        screen->PrintCX(5200, zSTRING(text.c_str()));
        screen->SetFont(font);
    }

    // the nearest fallen player that has a body here
    static oCNpc* ReviveNearestFallen(string& name, float& distance) {
        oCNpc* best = NULL;
        for (auto& pn : PlayerNpcs) {
            if (!pn.first || pn.first->GetAttribute(NPC_ATR_HITPOINTS) > 0 || pn.first->vobLeafList.GetNum() == 0) {
                continue;
            }
            float d = pn.first->GetPositionWorld().Distance(player->GetPositionWorld());
            if (!best || d < distance) {
                best = pn.first;
                name = pn.second;
                distance = d;
            }
        }
        return best;
    }

    // test hook and key: start helping the nearest fallen player
    bool ReviveStart() {
        string name;
        float distance = 0;
        auto fallen = ReviveNearestFallen(name, distance);
        if (!fallen || distance > REVIVE_RANGE || player->IsDead() || ReviveStartTime) {
            return false;
        }
        ReviveName = name;
        ReviveStartTime = CurrentMs;
        player->GetModel()->StartAni("T_PLUNDER", 1);
        return true;
    }

    void ReviveFriendLoop() {
        PluginState = "ReviveFriendLoop";

        if (WorldEditMode || (!ServerThread && !ClientThread) || !player || !Myself || IsLoadingLevel) {
            ReviveStartTime = 0;
            return;
        }

        if (player->IsDead()) {
            ReviveStartTime = 0;
            if (!PlayerNpcs.empty()) {
                ReviveDraw("You are down. Another player can help you up: " + ReviveKeyName() + " next to you.");
            }
            return;
        }

        string name;
        float distance = 0;
        auto fallen = ReviveNearestFallen(name, distance);
        if (!fallen) {
            ReviveStartTime = 0;
            return;
        }
        std::string shown = fallen->GetName(0).ToChar();

        if (ReviveStartTime) {
            if (name != ReviveName || distance > REVIVE_RANGE || player->IsUnconscious()) {
                ReviveStartTime = 0;
                ChatLog("You moved away: nobody was helped up.");
                return;
            }
            long long needed = CoopConfig.value("reviveSeconds", 5) * 1000LL;
            long long left = needed - (CurrentMs - ReviveStartTime);
            if (left > 0) {
                ReviveDraw("Helping " + shown + " up, stay close: " + std::to_string(left / 1000 + 1));
                return;
            }
            Myself->SyncRevived(ReviveName);
            ReviveStartTime = 0;
            ChatLog("Your friend is back alive!");
            WorldTestLog(json({ { "event", "revive_sent" }, { "name", std::string(ReviveName.ToChar()) } }));
            return;
        }

        if (distance > REVIVE_RANGE) {
            ReviveDraw(shown + " is down (" + std::to_string((int)(distance / 100)) + " m away).");
            return;
        }
        ReviveDraw(ReviveKeyName() + ": help " + shown + " up");
        if (zinput->KeyToggled(RevivePlayerKey)) {
            ReviveStart();
        }
    }
}
