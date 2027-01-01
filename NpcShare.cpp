namespace GOTHIC_ENGINE {
    // What a dialog does to the people of the world, for every player.
    //
    // Story sync shares script globals, told dialogs and the quest log. Dialog scripts also change
    // NPCs and the hero, and before this only the talker's copy knew: an NPC that should walk away,
    // guide or follow stood still (the host drives the NPCs), a guild was joined by one player only
    // while the others could never join one (the refusals are shared globals).
    //
    //   NPC_STATE   an NPC's daily routine, flags, type and the story marks in its AI variables,
    //               and the guild of the hero. Compared twice a second, only changes are sent; the
    //               host sends everything to a joining player and after a world was loaded.
    //   NPC_ATTACK  client: an NPC attacks our hero because of a dialog. The host's NPC attacks too.
    //   NPC_INSERT  a dialog put a new NPC or monster into the world.
    //   ROOM_GUILD  a dialog changed who may enter a room.
    //
    // NPCs that follow or guide "the hero" mean the local hero of the copy that runs them. The host
    // remembers who made them do so and lets their scripts see that player as the hero.
    //
    // Config "npcShare" (default true; the same value for every player).

    struct NpcShareState {
        int routine = 0;
        int flags = 0;
        int type = 0;
        std::vector<int> marks;
        bool operator==(const NpcShareState& o) const {
            return routine == o.routine && flags == o.flags && type == o.type && marks == o.marks;
        }
    };

    // Story marks only: the other AI variables are the bookkeeping of the running AI states.
    static const char* NpcShareMarkNames[] = {
        "AIV_PLAYERHASPICKEDMYPOCKET", "AIV_PASSGATE", "AIV_PARTYMEMBER", "AIV_TOUGHGUYNEWSOVERRIDE",
        "AIV_DUELLOST", "AIV_DROPDEADANDKILL", "AIV_IGNORE_MURDER", "AIV_IGNORE_THEFT",
        "AIV_IGNORE_SHEEPKILLER", "AIV_TOUGHGUY", "AIV_NEWSOVERRIDE", "AIV_ENEMYOVERRIDE",
        "AIV_LASTFIGHTCOMMENT", "AIV_LASTFIGHTAGAINSTPLAYER", "AIV_DEFEATEDBYPLAYER",
        "AIV_IGNORESFAKEGUILD", "AIV_NOFIGHTPARKER", "AIV_IGNORESARMOR",
    };
    static std::vector<int> NpcShareMarks;

    static std::map<string, NpcShareState> NpcShareBase;
    static bool NpcShareHaveBaseline = false;
    static int NpcShareGuildBase = 0;
    static long long NpcShareLastMs = 0;
    static long long NpcShareFullAtMs = 0;       // host: send everything at this time
    static bool NpcShareAskFull = false;         // client: ask the host for everything
    static std::map<string, string> NpcShareLeader;   // NPC -> the player it follows or guides
    // "WORLD|NPC": who the guides and companions belong to. Every player keeps this beside its own
    // save, so it survives loading and a restart: the player ids are given anew each time.
    static std::set<std::string> NpcShareMine;        // they follow or guide our hero
    static std::set<std::string> NpcShareOthers;      // they follow or guide another player
    static bool NpcShareApplying = false;
    bool NpcShareTestDialog = false;             // a test runs a dialog function without a dialog

    static long long NpcShareDialogMs = 0;       // when a dialog of our hero was last open
    static int NpcShareDialogChapter = 0;
    static std::set<oCNpc*> NpcShareAttackers;

    static bool NpcShareOn() {
        static bool on = CoopConfig.value("npcShare", true);
        return on && (ServerThread || ClientThread) && !IsCoopPaused && !IsLoadingLevel && player && ogame && parser;
    }

    static bool NpcShareInDialog() {
        return NpcShareTestDialog || !oCInformationManager::GetInformationManager().HasFinished();
    }

    static int NpcShareScriptInt(const char* name, int fallback) {
        auto sym = parser->GetSymbol(name);
        return sym ? sym->single_intdata : fallback;
    }

    static NpcShareState NpcShareRead(oCNpc* npc) {
        NpcShareState s;
        s.routine = npc->daily_routine;
        s.flags = npc->variousFlags;
        s.type = npc->npcType;
        for (int index : NpcShareMarks) {
            s.marks.push_back(npc->aiscriptvars[index]);
        }
        return s;
    }

    // humans only: monsters have no routine, and their marks belong to their AI
    static bool NpcShareWants(oCNpc* npc) {
        return npc && npc != player && !PlayerNpcs.count(npc) && npc->guild < 16;
    }

    static oCNpc* NpcShareTalkPartner() {
        auto& infoMan = oCInformationManager::GetInformationManager();
        return infoMan.HasFinished() ? NULL : infoMan.Npc != player ? infoMan.Npc : player->talkOther;
    }

    static json NpcShareToJson(const NpcShareState& s) {
        json j;
        auto sym = s.routine > 0 ? parser->GetSymbol(s.routine) : NULL;
        j["r"] = sym ? std::string(sym->name.ToChar()) : std::string("");
        j["f"] = s.flags;
        j["t"] = s.type;
        j["m"] = s.marks;
        return j;
    }

    // the guild of our hero; a transformed hero has a monster's guild for a while
    static int NpcShareHeroGuild() {
        return player->guild < 16 ? player->guild : NpcShareGuildBase;
    }

    static void NpcShareSend(json& npcs, int guild, bool full) {
        json j;
        j["type"] = NPC_STATE;
        j["id"] = std::string(MyselfId.ToChar());
        j["world"] = LevelCurrentKey();
        j["npcs"] = npcs;
        j["guild"] = guild;    // -1: not changed
        j["full"] = full;
        ReadyToSendJsons.enqueue(j);

        json t = { { "event", full ? "npc_state_sent_full" : "npc_state_sent" }, { "count", (int)npcs.size() }, { "guild", guild } };
        if (!full) {
            t["npcs"] = npcs;
        }
        WorldTestLog(t);
    }

    static std::string NpcShareKey(const string& unique) {
        return LevelCurrentKey() + "|" + std::string(string(unique).ToChar());
    }

    static void NpcShareSetOwner(const string& unique, bool mine) {
        (mine ? NpcShareMine : NpcShareOthers).insert(NpcShareKey(unique));
        (mine ? NpcShareOthers : NpcShareMine).erase(NpcShareKey(unique));
    }

    // the names of a set that are in this world
    static std::vector<std::string> NpcShareHere(const std::set<std::string>& keys) {
        std::vector<std::string> names;
        auto prefix = LevelCurrentKey() + "|";
        for (auto& key : keys) {
            if (key.compare(0, prefix.size(), prefix) == 0) {
                names.push_back(key.substr(prefix.size()));
            }
        }
        return names;
    }

    // forget those who went back to their own life
    static void NpcSharePruneOwners() {
        if (!ogame || !ogame->GetGameWorld()) {
            return;
        }
        for (auto keys : { &NpcShareMine, &NpcShareOthers }) {
            for (auto& name : NpcShareHere(*keys)) {
                string unique(name.c_str());
                if (UniqueNameToNpcList.count(unique) && !UniqueNameToNpcList[unique]->aiscriptvars[GetAivIndex("AIV_PARTYMEMBER", 15)]) {
                    keys->erase(NpcShareKey(unique));
                }
            }
        }
    }

    static std::string NpcShareSavePath(int slot) {
        return std::string(GothicExeFolderPath) + "\\..\\Saves\\" + (slot > 0 ? "savegame" + std::to_string(slot) : std::string("quicksave")) + "\\COOP.JSON";
    }

    void NpcShareWriteSave(int slot) {
        if (slot < 0) {
            return;    // a level change, not a save
        }
        NpcSharePruneOwners();
        std::ofstream f(NpcShareSavePath(slot));
        f << json({ { "mine", NpcShareMine }, { "others", NpcShareOthers } }).dump();
    }

    // before the load: NpcShareReset uses it when the world is there
    void NpcShareReadSave(int slot) {
        if (slot < 0) {
            return;
        }
        NpcShareMine.clear();
        NpcShareOthers.clear();
        try {
            std::ifstream f(NpcShareSavePath(slot));
            if (f.good()) {
                auto j = json::parse(f);
                NpcShareMine = j.value("mine", std::set<std::string>());
                NpcShareOthers = j.value("others", std::set<std::string>());
            }
        }
        catch (...) {
            // a save without this file, or a damaged one: nobody follows another player
        }
        WorldTestLog(json({ { "event", "npc_owners_loaded" }, { "slot", slot }, { "mine", NpcShareMine }, { "others", NpcShareOthers } }));
    }

    // client: the host has to know again who follows or guides us
    static void NpcShareClaimMine() {
        NpcSharePruneOwners();
        auto names = NpcShareHere(NpcShareMine);
        if (names.empty()) {
            return;
        }
        json j;
        j["type"] = NPC_STATE;
        j["id"] = std::string(MyselfId.ToChar());
        j["world"] = LevelCurrentKey();
        j["leads"] = names;
        ReadyToSendJsons.enqueue(j);
        WorldTestLog(json({ { "event", "npc_claim_sent" }, { "npcs", names } }));
    }

    // host: a player joined, or a world was loaded
    void NpcShareSendFullSoon() {
        NpcShareFullAtMs = GetCurrentMs() + 1500;
    }

    void NpcShareReset() {
        NpcShareHaveBaseline = false;
        NpcShareBase.clear();
        NpcShareAttackers.clear();
        NpcShareLeader.clear();
        if (ogame && ogame->GetGameWorld()) {
            for (auto& name : NpcShareHere(NpcShareOthers)) {
                NpcShareLeader[string(name.c_str())] = "";    // it waits until its player says so
            }
        }
        if (ServerThread) {
            NpcShareSendFullSoon();
        }
        NpcShareAskFull = ClientThread != NULL;
    }

    static void NpcShareStep(bool partnerToo) {
        if (NpcShareMarks.empty()) {
            for (auto name : NpcShareMarkNames) {
                int index = GetAivIndex(name, -1);
                if (index >= 0 && index < 100) {
                    NpcShareMarks.push_back(index);
                }
            }
        }
        auto partner = partnerToo ? NULL : NpcShareTalkPartner();
        bool full = ServerThread && NpcShareFullAtMs && CurrentMs >= NpcShareFullAtMs;

        json npcs = json::object();
        for (auto& pair : UniqueNameToNpcList) {
            auto npc = pair.second;
            if (!NpcShareWants(npc)) {
                continue;
            }
            // it stays with us until the dialog is over
            if (npc == partner && !full) {
                continue;
            }
            auto now = NpcShareRead(npc);
            auto base = NpcShareBase.find(pair.first);
            bool known = base != NpcShareBase.end();
            if (full || (NpcShareHaveBaseline && known && !(base->second == now))) {
                npcs[std::string(string(pair.first).ToChar())] = NpcShareToJson(now);
                if (known && base->second.routine != now.routine) {
                    NpcShareLeader.erase(pair.first);    // our own hero is the leader now
                    NpcShareSetOwner(pair.first, true);
                }
            }
            NpcShareBase[pair.first] = now;
        }

        int guild = NpcShareHeroGuild();
        bool guildChanged = NpcShareHaveBaseline && guild != NpcShareGuildBase;
        NpcShareGuildBase = guild;
        NpcShareHaveBaseline = true;

        if (full) {
            NpcShareFullAtMs = 0;
        }
        if (full || !npcs.empty() || guildChanged) {
            NpcShareSend(npcs, full || guildChanged ? guild : -1, full);
        }

        if (NpcShareAskFull && ClientThread) {
            NpcShareAskFull = false;
            json j;
            j["type"] = NPC_STATE;
            j["id"] = std::string(MyselfId.ToChar());
            j["ask"] = true;
            ReadyToSendJsons.enqueue(j);
        }

        // NPCs judge a player by its guild: give the bodies of the others the guild all share
        for (auto& pn : PlayerNpcs) {
            if (pn.first && pn.first->guild < 16 && pn.first->guild != guild) {
                pn.first->guild = guild;
                pn.first->SetTrueGuild(guild);
            }
        }
    }

    // send now what the next step would send (before leaving this world)
    void NpcShareFlush() {
        if (NpcShareOn() && NpcShareHaveBaseline) {
            NpcShareStep(true);
        }
    }

    // Client: someone attacks our hero because of what was said. The host's copy of that NPC knows
    // nothing of the dialog and would stay peaceful.
    static void NpcShareWatchAttacks() {
        if (!ClientThread || CurrentMs - NpcShareDialogMs > 4000) {
            NpcShareAttackers.clear();
            return;
        }
        for (auto& pn : SyncNpcs) {
            auto npc = pn.second ? pn.second->npc : NULL;
            if (!NpcShareWants(npc) || npc->IsDead() || NpcShareAttackers.count(npc) || npc->enemy != player
                || !npc->state.curState.valid || !npc->state.curState.name.CompareI("ZS_ATTACK")
                || (npc->GetPositionWorld() - player->GetPositionWorld()).LengthApprox() > 2500) {
                continue;
            }
            NpcShareAttackers.insert(npc);
            json j;
            j["type"] = NPC_ATTACK;
            j["id"] = std::string(MyselfId.ToChar());
            j["npc"] = std::string(string(pn.first).ToChar());
            j["reason"] = npc->aiscriptvars[GetAivIndex("AIV_ATTACKREASON", 9)];
            ReadyToSendJsons.enqueue(j);
            json t = j;
            t["event"] = "npc_attack_sent";
            WorldTestLog(t);
        }
    }

    // Host: a guide or companion of another player stays in the world. The engine takes NPCs out 50 m
    // from every player and puts them back only where their routine leads: at the end of the way.
    bool NpcShareKeepsInWorld(oCNpc* npc) {
        if (!ServerThread || !npc || NpcShareLeader.empty() || npc->IsDead() || !npc->aiscriptvars[GetAivIndex("AIV_PARTYMEMBER", 15)]) {
            return false;
        }
        auto unique = NpcToUniqueNameList.find(npc);
        return unique != NpcToUniqueNameList.end() && NpcShareLeader.count(unique->second);
    }

    // after a load the engine has them out of the world when our hero is far away
    static void NpcSharePutBack() {
        for (auto& pair : NpcShareLeader) {
            auto npc = UniqueNameToNpcList.count(pair.first) ? UniqueNameToNpcList[pair.first] : NULL;
            if (!NpcShareKeepsInWorld(npc) || npc->vobLeafList.GetNum() > 0) {
                continue;
            }
            auto at = npc->GetPositionWorld();
            if (at.LengthApprox() < 1.f) {
                continue;    // never was in the world
            }
            SpawnInsertAnywhere(npc, at);
            WorldTestLog(json({ { "event", "npc_put_back" }, { "npc", std::string(string(pair.first).ToChar()) }, { "done", npc->vobLeafList.GetNum() > 0 } }));
        }
    }

    void NpcShareLoop() {
        if (!NpcShareOn()) {
            return;
        }
        if (NpcShareInDialog()) {
            if (CurrentMs - NpcShareDialogMs > 1000) {
                NpcShareDialogChapter = NpcShareScriptInt("KAPITEL", 0);
            }
            NpcShareDialogMs = CurrentMs;
        }
        NpcShareWatchAttacks();
        if (CurrentMs - NpcShareLastMs >= 500 && !UniqueNameToNpcList.empty()) {
            NpcShareLastMs = CurrentMs;
            NpcShareStep(false);
            NpcSharePutBack();
        }
    }

    static void NpcShareJoinGuild(int guild) {
        if (guild < 0 || guild >= 16 || guild == NpcShareHeroGuild()) {
            return;
        }
        if (player->guild < 16) {
            player->guild = guild;
        }
        player->SetTrueGuild(guild);
        NpcShareGuildBase = guild;
        auto name = parser->GetSymbol("TXT_GUILDS");
        std::string text = name && name->stringdata && guild < (int)name->ele ? name->stringdata[guild].ToChar() : "";
        ChatLog(string::Combine("Your guild now: %s", string(text.c_str())));
        WorldTestLog(json({ { "event", "guild_applied" }, { "guild", guild }, { "name", text } }));
    }

    static void NpcShareApplyState(json& e) {
        if (e.value("ask", false)) {
            if (ServerThread) {
                NpcShareSendFullSoon();
            }
            return;
        }
        auto from = string(e.value("id", std::string("")).c_str());
        if (e.contains("leads")) {
            if (ServerThread && e.value("world", std::string("")) == LevelCurrentKey()) {
                for (auto& name : e["leads"]) {
                    string unique(name.get<std::string>().c_str());
                    NpcShareLeader[unique] = from;
                    NpcShareSetOwner(unique, false);
                }
                WorldTestLog(json({ { "event", "npc_claim_applied" }, { "from", std::string(from.ToChar()) }, { "npcs", e["leads"] } }));
            }
            return;
        }
        bool full = e.value("full", false);
        int guild = e.value("guild", -1);
        // a host without a guild does not take a joining player's guild away
        if (!full || guild > 0) {
            NpcShareJoinGuild(guild);
        }
        if (e.value("world", std::string("")) != LevelCurrentKey()) {
            return;
        }
        int applied = 0, routines = 0;
        auto partner = NpcShareTalkPartner();
        for (auto& item : e["npcs"].items()) {
            auto unique = string(item.key().c_str());
            if (!UniqueNameToNpcList.count(unique)) {
                continue;
            }
            auto npc = UniqueNameToNpcList[unique];
            if (!NpcShareWants(npc)) {
                continue;
            }
            auto& v = item.value();
            applied++;
            npc->variousFlags = v.value("f", npc->variousFlags);
            npc->npcType = v.value("t", npc->npcType);
            auto marks = v.value("m", json::array());
            for (size_t i = 0; i < marks.size() && i < NpcShareMarks.size(); i++) {
                npc->aiscriptvars[NpcShareMarks[i]] = marks[i].get<int>();
            }
            auto name = v.value("r", std::string(""));
            int routine = name.empty() ? 0 : parser->GetIndex(zSTRING(name.c_str()));
            if (routine > 0 && routine != npc->daily_routine) {
                routines++;
                npc->state.ChangeRoutine(routine);
                if (!full) {
                    NpcShareLeader[unique] = from;
                    NpcShareSetOwner(unique, false);
                }
                // what AI_ContinueRoutine does after a dialog; whoever talks to us goes afterwards
                if (npc != partner && !npc->IsDead() && !npc->IsUnconscious()) {
                    npc->GetEM()->KillMessages();
                    npc->ClearEM();
                    npc->state.StartRtnState(TRUE);
                }
            }
            NpcShareBase[unique] = NpcShareRead(npc);
        }
        WorldTestLog(json({ { "event", "npc_state_applied" }, { "from", std::string(from.ToChar()) }, { "full", full },
            { "npcs", applied }, { "routines", routines } }));
        if (full && ClientThread) {
            NpcShareClaimMine();
        }
    }

    static void NpcShareApplyAttack(json& e) {
        if (!ServerThread) {
            return;
        }
        auto unique = string(e.value("npc", std::string("")).c_str());
        auto from = string(e.value("id", std::string("")).c_str());
        auto npc = UniqueNameToNpcList.count(unique) ? UniqueNameToNpcList[unique] : NULL;
        auto target = PlayerNameToNpc.count(from) ? PlayerNameToNpc[from] : NULL;
        bool can = npc && target && !npc->IsDead() && !npc->IsUnconscious() && !target->IsDead() && npc->vobLeafList.GetNum() > 0;
        if (can) {
            // the same as B_Attack(npc, target, reason, 1) of the scripts
            int reason = e.value("reason", 0);
            auto set = [&](const char* name, int value) {
                int index = GetAivIndex(name, -1);
                if (index >= 0 && index < 100) {
                    npc->aiscriptvars[index] = value;
                }
            };
            set("AIV_ATTACKREASON", reason);
            set("AIV_LASTPLAYERAR", reason);
            set("AIV_WAITBEFOREATTACK", 1);
            set("AIV_LASTFIGHTAGAINSTPLAYER", NpcShareScriptInt("FIGHT_CANCEL", 3));
            set("AIV_LASTFIGHTCOMMENT", FALSE);
            npc->GetEM()->KillMessages();
            npc->ClearEM();
            npc->SetEnemy(target);
            auto msg = new oCMsgState(oCMsgState::EV_STARTSTATE, parser->GetIndex("ZS_ATTACK"), 0, "");
            msg->other = target;       // the state would have nobody to fight without it
            msg->endOldState = FALSE;
            npc->GetEM()->OnMessage(msg, npc);
        }
        WorldTestLog(json({ { "event", "npc_attack_applied" }, { "npc", std::string(unique.ToChar()) }, { "done", can } }));
    }

    // Called on the main thread from ProcessCoopPacket.
    void NpcShareApply(json& e) {
        static bool on = CoopConfig.value("npcShare", true);
        if (!on || !ogame || !player || IsLoadingLevel) {
            return;
        }
        auto type = e["type"].get<int>();
        NpcShareApplying = true;
        if (type == NPC_STATE) {
            NpcShareApplyState(e);
        }
        else if (type == NPC_ATTACK) {
            NpcShareApplyAttack(e);
        }
        else if (e.value("world", std::string("")) == LevelCurrentKey()) {
            if (type == NPC_INSERT) {
                int instance = parser->GetIndex(zSTRING(e.value("npc", std::string("")).c_str()));
                auto npc = instance > 0 ? ogame->spawnman->SpawnNpc(instance, zSTRING(e.value("wp", std::string("")).c_str()), 0.f) : NULL;
                WorldTestLog(json({ { "event", "npc_inserted" }, { "npc", e.value("npc", std::string("")) }, { "done", npc != NULL } }));
            }
            else if (type == ROOM_GUILD) {
                ogame->GetPortalRoomManager()->AssignPortalToGuild(zSTRING(e.value("room", std::string("")).c_str()), e.value("guild", 0));
            }
        }
        NpcShareApplying = false;
    }

    // Starting a chapter also fills the world with NPCs, and every copy does that itself (see
    // StoryRunPendingChapter): those must not be sent. The scripts set the chapter first and the
    // flag ENTER<world>_KAPITEL<n> last.
    static bool NpcShareChapterFillsWorld() {
        int chapter = NpcShareScriptInt("KAPITEL", 0);
        if (chapter == NpcShareDialogChapter) {
            return false;
        }
        auto world = LevelCurrentKey();
        std::string shortName = world == "NEWWORLD" ? "NW" : world == "OLDWORLD" ? "OW" : world == "ADDONWORLD" ? "ADW" : "DI";
        auto flag = "ENTER" + shortName + "_KAPITEL" + std::to_string(chapter);
        return NpcShareScriptInt(flag.c_str(), TRUE) == FALSE;
    }

#if ENGINE >= Engine_G2
    oCNpc* __fastcall oCSpawnManager_SpawnNpcInst(oCSpawnManager*, void*, int, zSTRING const&, float);
    CInvoke<oCNpc*(__thiscall*)(oCSpawnManager*, int, zSTRING const&, float)> Ivk_oCSpawnManager_SpawnNpcInst(0x00778B20, &oCSpawnManager_SpawnNpcInst);
    oCNpc* __fastcall oCSpawnManager_SpawnNpcInst(oCSpawnManager* _this, void* vtable, int instance, zSTRING const& wp, float delay) {
        if (!NpcShareApplying && NpcShareOn() && NpcShareInDialog() && !NpcShareChapterFillsWorld()) {
            auto sym = parser->GetSymbol(instance);
            if (sym) {
                json j;
                j["type"] = NPC_INSERT;
                j["id"] = std::string(MyselfId.ToChar());
                j["world"] = LevelCurrentKey();
                j["npc"] = std::string(sym->name.ToChar());
                j["wp"] = std::string(zSTRING(wp).ToChar());
                ReadyToSendJsons.enqueue(j);
                json t = j;
                t["event"] = "npc_insert_sent";
                WorldTestLog(t);
            }
        }
        return Ivk_oCSpawnManager_SpawnNpcInst(_this, instance, wp, delay);
    }

    void __fastcall oCPortalRoomManager_AssignPortalToGuild(oCPortalRoomManager*, void*, zSTRING const&, int);
    CInvoke<void(__thiscall*)(oCPortalRoomManager*, zSTRING const&, int)> Ivk_oCPortalRoomManager_AssignPortalToGuild(0x007729E0, &oCPortalRoomManager_AssignPortalToGuild);
    void __fastcall oCPortalRoomManager_AssignPortalToGuild(oCPortalRoomManager* _this, void* vtable, zSTRING const& room, int guild) {
        if (!NpcShareApplying && NpcShareOn() && NpcShareInDialog()) {
            json j;
            j["type"] = ROOM_GUILD;
            j["id"] = std::string(MyselfId.ToChar());
            j["world"] = LevelCurrentKey();
            j["room"] = std::string(zSTRING(room).ToChar());
            j["guild"] = guild;
            ReadyToSendJsons.enqueue(j);
        }
        Ivk_oCPortalRoomManager_AssignPortalToGuild(_this, room, guild);
    }

    // host: the body of the player who made this NPC follow or guide, fallen or not (the NPC stays
    // with it until somebody helps the player up); NULL if that is our own hero
    static oCNpc* NpcShareLeaderOf(oCNpc* npc) {
        auto unique = NpcToUniqueNameList.find(npc);
        auto leader = unique == NpcToUniqueNameList.end() ? NpcShareLeader.end() : NpcShareLeader.find(unique->second);
        if (leader == NpcShareLeader.end() || !PlayerNameToNpc.count(leader->second)) {
            return NULL;
        }
        return PlayerNameToNpc[leader->second];
    }

    // host: the body of the player this NPC follows or guides; NULL if that is our own hero
    static oCNpc* NpcShareLeaderBody(oCNpc* npc) {
        if (!ServerThread || NpcShareLeader.empty() || !npc || !npc->state.curState.valid) {
            return NULL;
        }
        auto& state = npc->state.curState.name;
        if (!state.CompareI("ZS_FOLLOW_PLAYER") && !state.CompareI("ZS_GUIDE_PLAYER")) {
            return NULL;
        }
        return NpcShareLeaderOf(npc);
    }

    int __fastcall oCNpc_AssessPlayer_S(oCNpc*, void*, oCNpc*);
    CInvoke<int(__thiscall*)(oCNpc*, oCNpc*)> Ivk_oCNpc_AssessPlayer_S(0x0075A740, &oCNpc_AssessPlayer_S);

    // A guide walks its whole way in one go; what makes it wait is that it notices its hero more
    // than 8 m behind (B_AssessGuidePlayer, once a second). It never notices another player's body.
    static void NpcShareGuideLooksBack(oCNpc* npc, oCNpc* leader) {
        static std::map<oCNpc*, long long> lastMs;
        if (!npc->state.curState.name.CompareI("ZS_GUIDE_PLAYER") || CurrentMs - lastMs[npc] < 1000
            || npc->vobLeafList.GetNum() == 0 || npc->IsUnconscious() || npc->IsDead()) {
            return;
        }
        lastMs[npc] = CurrentMs;
        // nearer than 8 m the script greets or judges the player: that belongs to the player's own game
        if (npc->GetDistanceToVob(*leader) > 800.f) {
            Ivk_oCNpc_AssessPlayer_S(npc, leader);
        }
    }

    // Host: its player is not here (not connected again yet, or gone). It waits where it is, or it
    // would go the whole way alone. When our own hero comes to it, it goes with us until then.
    static bool NpcShareWaitsForOwner(oCNpc* npc) {
        static std::set<oCNpc*> stopped;
        if (!ServerThread || NpcShareLeader.empty() || !npc || !npc->state.curState.valid
            || (!npc->state.curState.name.CompareI("ZS_FOLLOW_PLAYER") && !npc->state.curState.name.CompareI("ZS_GUIDE_PLAYER"))) {
            return false;
        }
        auto unique = NpcToUniqueNameList.find(npc);
        auto leader = unique == NpcToUniqueNameList.end() ? NpcShareLeader.end() : NpcShareLeader.find(unique->second);
        if (leader == NpcShareLeader.end() || PlayerNameToNpc.count(leader->second)) {
            stopped.erase(npc);
            return false;
        }
        if (npc->GetDistanceToVob(*player) < 800.f) {
            NpcShareLeader.erase(leader);
            stopped.erase(npc);
            return false;
        }
        if (stopped.insert(npc).second) {
            npc->GetEM()->KillMessages();    // the way it was walking
            npc->ClearEM();
        }
        // let it begin the state or go over to another one (a fight); only its loop has to wait
        return npc->state.curState.phase == 0 && !npc->state.nextState.valid;
    }

    int __fastcall oCNpc_States_DoAIState(oCNpc_States*, void*);
    CInvoke<int(__thiscall*)(oCNpc_States*)> Ivk_oCNpc_States_DoAIState(0x0076D1A0, &oCNpc_States_DoAIState);
    int __fastcall oCNpc_States_DoAIState(oCNpc_States* _this, void* vtable) {
        if (NpcShareWaitsForOwner(_this->npc)) {
            return FALSE;
        }
        auto leader = NpcShareLeaderBody(_this->npc);
        if (!leader) {
            return Ivk_oCNpc_States_DoAIState(_this);
        }
        parser->SetInstance("HERO", leader);
        NpcShareGuideLooksBack(_this->npc, leader);
        int result = Ivk_oCNpc_States_DoAIState(_this);
        parser->SetInstance("HERO", player);
        return result;
    }

    // our hero comes near somebody who follows or guides another player: that would stop it
    int __fastcall oCNpc_AssessPlayer_S(oCNpc* _this, void* vtable, oCNpc* other) {
        if (NpcShareLeaderBody(_this)) {
            return FALSE;
        }
        return Ivk_oCNpc_AssessPlayer_S(_this, other);
    }
#endif
}
