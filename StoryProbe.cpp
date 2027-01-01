namespace GOTHIC_ENGINE {
    static json DialogVec(const zVEC3& v);                                                      // DialogShare.cpp
    static void DialogSend(json j);
    static void DialogLookupOU(const std::string& ou, std::string& text, std::string& wav);
    // Test-only probes for the shared-story research, driven by AutoTest. Keys in "autotest":
    //   "storyEveryMs": 10000     snapshot of story state (script ints, told infos, log, xp);
    //                             changes since the last snapshot go to GothicCoopTest.log,
    //                             the full state to GothicCoopStory.json
    //   "nearRadius": 3000        state lines list NPCs within this range (0 = off)
    //   "dumpNpcs": true          all NPCs with positions to GothicCoopNpcs.json at world load
    //   "talks": [[ms, "PC_PSIONIC", 3]]   at ms after world load: walk up to that NPC, start a
    //                             talk the way the game does (AssessTalk), pick up to 3 choices
    //                             (the first in the list each time), then leave

    static long long ProbeStoryEveryMs = 0;
    static long long ProbeLastStoryMs = -1;
    static int ProbeNearRadius = 0;
    static bool ProbeDumpNpcs = false;
    static bool ProbePauseDuringTalk = false;  // "pauseDuringTalk": press F2 (pause sync) around the talk
    static bool ProbePausedForTalk = false;
    static bool ProbeNpcsDumped = false;

    struct ProbeTalk { long long at; std::string npc; int choices; };
    static std::vector<ProbeTalk> ProbeTalks;
    // "pokes": [[ms, "told", "DIA_X"], [ms, "int", "NAME", 5]]: a story change made by the bot, to
    // test the client-to-host direction of story sync without a dialog
    static std::vector<json> ProbePokes;
    json WorldPokeForTest(const std::string& what);
    void DevStrongHero();                             // DevMenu.cpp
    json TimeSetForTest(int hour);                    // TimeShare.cpp   // WorldShare.cpp
    static size_t ProbeNextPoke = 0;
    static size_t ProbeNextTalk = 0;
    static bool ProbeTalkActive = false;
    static long long ProbeTalkStartMs = 0;
    static long long ProbeTalkLastChoiceMs = 0;
    static int ProbeTalkChoicesLeft = 0;
    static std::string ProbeTalkNpc;
    static oCNpc* ProbeTalkNpcPtr = NULL;

    static std::vector<zCPar_Symbol*> ProbeIntSymbols;
    static std::vector<int> ProbeIntValues;      // flattened, in ProbeIntSymbols order
    static std::vector<std::string> ProbeIntNames;
    static std::vector<int> ProbeTold;
    static std::vector<std::string> ProbeInfoNames;
    static int ProbeTopics = -1, ProbeEntries = -1;
    static bool ProbeHaveSnapshot = false;

    static int ProbeNearRadiusValue() {
        return ProbeNearRadius;
    }

    static void StoryProbeReadConfig(json& c) {
        ProbeStoryEveryMs = c.value("storyEveryMs", 0);
        ProbeNearRadius = c.value("nearRadius", 0);
        ProbeDumpNpcs = c.value("dumpNpcs", false);
        ProbePauseDuringTalk = c.value("pauseDuringTalk", false);
        if (c.contains("pokes")) {
            for (auto& p : c["pokes"]) {
                ProbePokes.push_back(p);
            }
        }
        if (c.contains("talks")) {
            for (auto& t : c["talks"]) {
                ProbeTalks.push_back({ t[0].get<long long>(), t[1].get<std::string>(), t.size() > 2 ? t[2].get<int>() : 3 });
            }
        }
    }

    static std::string ProbeUpper(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), ::toupper);
        return s;
    }

    // Global int variables of the game scripts (no constants, class fields or function locals).
    static void ProbeCollectSymbols() {
        auto& table = parser->symtab.table;
        for (int i = 0; i < table.GetNum(); i++) {
            auto sym = table[i];
            if (!sym || sym->type != zPAR_TYPE_INT || (sym->flags & (zPAR_FLAG_CONST | zPAR_FLAG_CLASSVAR | zPAR_FLAG_EXTERNAL))) {
                continue;
            }
            std::string name = sym->name.ToChar();
            if (name.find('.') != std::string::npos) {
                continue;
            }
            ProbeIntSymbols.push_back(sym);
            for (unsigned int e = 0; e < (sym->ele ? sym->ele : 1); e++) {
                ProbeIntNames.push_back(sym->ele > 1 ? name + "[" + std::to_string(e) + "]" : name);
            }
        }
    }

    static std::vector<int> ProbeReadInts() {
        std::vector<int> v;
        v.reserve(ProbeIntNames.size());
        for (auto sym : ProbeIntSymbols) {
            unsigned int n = sym->ele ? sym->ele : 1;
            for (unsigned int e = 0; e < n; e++) {
                v.push_back(n > 1 ? (sym->intdata ? sym->intdata[e] : 0) : sym->single_intdata);
            }
        }
        return v;
    }

    static void ProbeReadInfos(std::vector<int>& told, std::vector<std::string>* names) {
        auto im = ogame->GetInfoManager();
        if (!im) {
            return;
        }
        for (auto node = im->infoList.next; node; node = node->next) {
            if (!node->data) {
                continue;
            }
            told.push_back(node->data->told);
            if (names) {
                names->push_back(node->data->name.ToChar());
            }
        }
    }

    static void ProbeReadLog(int& topics, int& entries, json* titles) {
        topics = 0;
        entries = 0;
        auto& lm = oCLogManager::GetLogManager();
        for (auto node = lm.m_lstTopics.next; node; node = node->next) {
            if (!node->data) {
                continue;
            }
            topics++;
            entries += node->data->m_lstEntries.GetNumInList();
            if (titles) {
                titles->push_back({ std::string(node->data->m_strDescription.ToChar()), (int)node->data->m_enuStatus, node->data->m_lstEntries.GetNumInList() });
            }
        }
    }

    static void ProbeStorySnapshot() {
        if (ProbeIntSymbols.empty()) {
            ProbeCollectSymbols();
        }

        auto ints = ProbeReadInts();
        std::vector<int> told;
        std::vector<std::string> infoNames;
        ProbeReadInfos(told, &infoNames);
        int topics, entries;
        json titles = json::array();
        ProbeReadLog(topics, entries, &titles);

        json j;
        j["event"] = "story";
        j["ints"] = (int)ints.size();
        j["infos"] = (int)told.size();
        j["told"] = (int)std::count_if(told.begin(), told.end(), [](int t) { return t != 0; });
        j["topics"] = topics;
        j["entries"] = entries;
        j["xp"] = (long long)player->experience_points;
        j["lp"] = (long long)player->learn_points;
        j["level"] = player->level;

        if (ProbeHaveSnapshot) {
            json changed = json::array();
            int nChanged = 0;
            for (size_t i = 0; i < ints.size() && i < ProbeIntValues.size(); i++) {
                if (ints[i] != ProbeIntValues[i]) {
                    if (nChanged++ < 60) {
                        changed.push_back({ ProbeIntNames[i], ProbeIntValues[i], ints[i] });
                    }
                }
            }
            j["changedCount"] = nChanged;
            j["changed"] = changed;

            json newTold = json::array();
            for (size_t i = 0; i < told.size() && i < ProbeTold.size(); i++) {
                if (told[i] && !ProbeTold[i]) {
                    newTold.push_back(infoNames[i]);
                }
            }
            j["newTold"] = newTold;
            j["topicsDelta"] = topics - ProbeTopics;
            j["entriesDelta"] = entries - ProbeEntries;
        }
        AutoTestWrite(j);

        // full state, overwritten each time, for comparing the two copies afterwards
        json full;
        full["wall"] = CurrentMs;
        full["nick"] = std::string(MyNickname.ToChar());
        json intsObj = json::object();
        for (size_t i = 0; i < ints.size(); i++) {
            intsObj[ProbeIntNames[i]] = ints[i];
        }
        full["ints"] = intsObj;
        json toldNames = json::array();
        for (size_t i = 0; i < told.size(); i++) {
            if (told[i]) {
                toldNames.push_back(infoNames[i]);
            }
        }
        full["told"] = toldNames;
        full["log"] = titles;
        full["xp"] = (long long)player->experience_points;
        std::ofstream f(std::string(GothicExeFolderPath) + "\\GothicCoopStory.json", std::ios_base::trunc | std::ios_base::out);
        f << full.dump(-1, ' ', false, json::error_handler_t::replace);

        ProbeIntValues = ints;
        ProbeTold = told;
        ProbeInfoNames = infoNames;
        ProbeTopics = topics;
        ProbeEntries = entries;
        ProbeHaveSnapshot = true;
    }

    static std::string ProbeActiveAni(oCNpc* npc) {
        auto model = npc->GetModel();
        if (!model || model->numActiveAnis <= 0) {
            return "";
        }
        auto active = model->aniChannels[0];
        if (!active || !active->protoAni) {
            return "";
        }
        return active->protoAni->aniName.ToChar();
    }

    static json StoryNearAround(zVEC3 me) {
        json list = json::array();
        if (ProbeNearRadius <= 0) {
            return list;
        }

        std::vector<std::pair<float, oCNpc*>> closeNpcs;
        for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
            auto npc = node->data;
            if (!npc || npc == player || PlayerNpcs.count(npc)) {
                continue;
            }
            float d = (npc->GetPositionWorld() - me).LengthApprox();
            if (d < ProbeNearRadius) {
                closeNpcs.push_back({ d, npc });
            }
        }
        std::sort(closeNpcs.begin(), closeNpcs.end(), [](auto& a, auto& b) { return a.first < b.first; });

        for (size_t i = 0; i < closeNpcs.size() && i < 15; i++) {
            auto npc = closeNpcs[i].second;
            json n;
            n["n"] = std::string(npc->GetInstanceName().ToChar());
            n["p"] = AutoTestPos(npc);
            n["hp"] = npc->GetAttribute(NPC_ATR_HITPOINTS);
            n["ani"] = ProbeActiveAni(npc);
            n["bs"] = npc->GetBodyState();
            n["state"] = std::string(npc->state.curState.name.ToChar());
            n["inWorld"] = npc->vobLeafList.GetNum() > 0;
            if (NpcToUniqueNameList.count(npc)) {
                auto unique = NpcToUniqueNameList[npc];
                n["u"] = std::string(unique.ToChar());
                n["synced"] = SyncNpcs.count(unique) > 0;      // client: driven by the host
                n["broadcast"] = BroadcastNpcs.count(unique) > 0; // host: sent to clients
            }
            list.push_back(n);
        }
        return list;
    }

    static json StoryNearNpcs() {
        return StoryNearAround(player->GetPositionWorld());
    }

    // Host only: NPCs in the host's world around where each remote player last said it was.
    static json StoryNearFriends() {
        json out = json::object();
        if (!ServerThread) {
            return out;
        }
        for (auto& pair : SyncNpcs) {
            auto remote = pair.second;
            if (remote && IsCoopPlayer(remote->name) && remote->lastPositionFromServer) {
                auto p = *remote->lastPositionFromServer;
                json entry;
                entry["at"] = json::array({ (int)p[0], (int)p[1], (int)p[2] });
                entry["npcs"] = StoryNearAround(p);
                out[std::string(remote->name.ToChar())] = entry;
            }
        }
        return out;
    }

    static void ProbeDumpAllNpcs() {
        json all = json::array();
        for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
            auto npc = node->data;
            if (!npc || npc == player) {
                continue;
            }
            all.push_back({ std::string(npc->GetInstanceName().ToChar()), AutoTestPos(npc), npc->GetAttribute(NPC_ATR_HITPOINTS) });
        }
        // waypoints exist whether or not NPCs are spawned around them: good teleport targets
        json wps = json::array();
        auto wayNet = ogame->GetWorld()->wayNet;
        for (auto node = wayNet ? wayNet->wplist.next : NULL; node; node = node->next) {
            if (node->data) {
                auto& p = node->data->pos;
                wps.push_back({ std::string(node->data->name.ToChar()), json::array({ (int)p[0], (int)p[1], (int)p[2] }) });
            }
        }
        json out;
        out["npcs"] = all;
        out["waypoints"] = wps;
        std::ofstream f(std::string(GothicExeFolderPath) + "\\GothicCoopNpcs.json", std::ios_base::trunc | std::ios_base::out);
        f << out.dump(-1, ' ', false, json::error_handler_t::replace);
        json j; j["event"] = "npcs_dumped"; j["count"] = (int)all.size(); j["waypoints"] = (int)wps.size();
        AutoTestWrite(j);
    }

    static oCNpc* ProbeFindNpc(const std::string& instance) {
        auto want = ProbeUpper(instance);
        for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
            auto npc = node->data;
            if (npc && npc != player && ProbeUpper(npc->GetInstanceName().ToChar()) == want) {
                return npc;
            }
        }
        return NULL;
    }

    extern bool NpcShareTestDialog;    // NpcShare.cpp
    void NpcShareLoop();

    static void ProbeTalkLoop(long long elapsed) {
        auto& infoMan = oCInformationManager::GetInformationManager();

        if (!ProbeTalkActive && ProbeNextTalk < ProbeTalks.size() && elapsed >= ProbeTalks[ProbeNextTalk].at) {
            auto& t = ProbeTalks[ProbeNextTalk++];
            auto npc = ProbeFindNpc(t.npc);
            json j;
            j["event"] = "talk_start";
            j["npc"] = t.npc;
            j["found"] = npc != NULL;
            if (npc && ProbePauseDuringTalk && ClientThread && !IsCoopPaused) {
                // the same as the F2 key while connected: pause world sync
                IsCoopPaused = true;
                rtnMan->RestartRoutines();
                ProbePausedForTalk = true;
                j["paused"] = true;
            }
            if (npc) {
                // stand next to the NPC, like a player walking up to it
                auto p = npc->GetPositionWorld();
                player->SetCollDet(FALSE);
                // the client walks up from the other side, so the two heroes do not stand in each other
                float side = ClientThread ? -150.f : 120.f;
                player->SetPositionWorld(zVEC3(p[0] + side, p[1] + 20, p[2]));
                player->SetCollDet(TRUE);
                j["npcPos"] = AutoTestPos(npc);
                j["assess"] = npc->AssessTalk_S(player);
                // what the script's AI_ProcessInfos(self) does in ZS_Talk: the NPC opens its infos
                // target the NPC itself: with the hero as target the information manager took the hero as its NPC
                auto msg = new oCMsgConversation(oCMsgConversation::EV_PROCESSINFOS, (zCVob*)npc);
                npc->GetEM()->OnMessage(msg, player);
                ProbeTalkActive = true;
                ProbeTalkStartMs = elapsed;
                ProbeTalkLastChoiceMs = elapsed;
                ProbeTalkChoicesLeft = t.choices;
                ProbeTalkNpc = t.npc;
                ProbeTalkNpcPtr = npc;
            }
            AutoTestWrite(j);
            return;
        }

        if (!ProbeTalkActive) {
            return;
        }

        bool open = !infoMan.HasFinished();
        if (open && infoMan.IsWaitingForSelection && elapsed - ProbeTalkLastChoiceMs >= 1500) {
            ProbeTalkLastChoiceMs = elapsed;
            json j;
            j["event"] = "talk_choice";
            j["npc"] = ProbeTalkNpc;
            j["indexBye"] = infoMan.IndexBye;
            j["imNpc"] = infoMan.Npc ? std::string(infoMan.Npc->GetInstanceName().ToChar()) : std::string("null");
            j["imPlayer"] = infoMan.Player == player;
            j["imFinished"] = (bool)infoMan.HasFinished();
            j["session"] = ServerThread ? "server" : (ClientThread ? "client" : "none");
            // the infos the player can pick now, in menu order (EXIT, nr 999, comes last)
            auto im = ogame->GetInfoManager();
            // argument order is not documented: use whichever order yields infos
            int countNP = im->GetInfoCountUnimportant(ProbeTalkNpcPtr, player);
            int countPN = im->GetInfoCountUnimportant(player, ProbeTalkNpcPtr);
            j["countNpcPlayer"] = countNP;
            j["countPlayerNpc"] = countPN;
            j["countAll"] = im->GetInfoCount(player, ProbeTalkNpcPtr);
            bool playerFirst = countPN > countNP;
            int count = playerFirst ? countPN : countNP;
            json offered = json::array();
            oCInfo* pick = NULL;
            oCInfo* exitInfo = NULL;
            for (int i = 0; i < count; i++) {
                auto info = playerFirst ? im->GetInfoUnimportant(player, ProbeTalkNpcPtr, i) : im->GetInfoUnimportant(ProbeTalkNpcPtr, player, i);
                if (!info) {
                    continue;
                }
                std::string name = info->name.ToChar();
                offered.push_back(name);
                bool isExit = name.find("EXIT") != std::string::npos || name.find("ENDE") != std::string::npos;
                if (isExit && !exitInfo) {
                    exitInfo = info;
                }
                if (!isExit && !pick) {
                    pick = info;
                }
            }
            j["offered"] = offered;
            if (ProbeTalkChoicesLeft-- > 0 && pick) {
                j["pick"] = std::string(pick->name.ToChar());
                infoMan.OnInfo(pick);
            }
            else if (exitInfo) {
                j["pick"] = std::string(exitInfo->name.ToChar());
                infoMan.OnInfo(exitInfo);
            }
            else {
                j["pick"] = "exit";
                infoMan.Exit();
            }
            AutoTestWrite(j);
        }

        // finished: the dialog was opened and is closed again, or nothing opened within 20 s
        bool everOpened = elapsed - ProbeTalkStartMs > 2000;
        if ((everOpened && !open && elapsed - ProbeTalkLastChoiceMs > 2000) || elapsed - ProbeTalkStartMs > 60000) {
            json j;
            j["event"] = "talk_end";
            j["npc"] = ProbeTalkNpc;
            j["ms"] = elapsed - ProbeTalkStartMs;
            j["timedOut"] = elapsed - ProbeTalkStartMs > 60000;
            if (open) {
                infoMan.Exit();
            }
            if (ProbePausedForTalk) {
                IsCoopPaused = false;
                rtnMan->RestartRoutines();
                ProbePausedForTalk = false;
                j["resumed"] = true;
            }
            AutoTestWrite(j);
            ProbeTalkActive = false;
        }
    }

    void StoryProbeLoop(long long elapsed, bool sessionStarted) {
        if (ProbeDumpNpcs && !ProbeNpcsDumped && elapsed > 3000) {
            ProbeNpcsDumped = true;
            ProbeDumpAllNpcs();
        }

        if (ProbeStoryEveryMs > 0 && (ProbeLastStoryMs < 0 || elapsed - ProbeLastStoryMs >= ProbeStoryEveryMs)) {
            ProbeLastStoryMs = elapsed;
            ProbeStorySnapshot();
        }

        if (sessionStarted) {
            ProbeTalkLoop(elapsed);
            while (ProbeNextPoke < ProbePokes.size() && elapsed >= ProbePokes[ProbeNextPoke][0].get<long long>()) {
                auto& p = ProbePokes[ProbeNextPoke++];
                auto kind = p[1].get<std::string>();
                auto name = p[2].get<std::string>();
                json j;
                j["event"] = "poke";
                j["kind"] = kind;
                j["name"] = name;
                if (kind == "told") {
                    auto im = ogame->GetInfoManager();
                    bool done = false;
                    for (auto node = im ? im->infoList.next : NULL; node; node = node->next) {
                        if (node->data && name == node->data->name.ToChar()) {
                            node->data->told = TRUE;
                            done = true;
                        }
                    }
                    j["done"] = done;
                }
                else if (kind == "save" || kind == "load") {
                    // the game's own save/load (the coop hooks see it like a menu save/load)
                    int slot = p[3].get<int>();
                    j["slot"] = slot;
                    if (kind == "save") {
                        ogame->WriteSavegame(slot, TRUE);
                    }
                    else {
                        ogame->LoadSavegame(slot, TRUE);
                    }
                    j["done"] = true;
                    j["me"] = AutoTestPos(player);
                }
                else if (kind == "slay") {
                    // our hero kills the nearest NPC of that instance within 30 m, like with a weapon
                    oCNpc* best = NULL;
                    float bestDist = 3000;
                    for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
                        auto npc = node->data;
                        if (npc && npc != player && !npc->IsDead() && ProbeUpper(npc->GetInstanceName().ToChar()) == ProbeUpper(name)) {
                            float d = (npc->GetPositionWorld() - player->GetPositionWorld()).LengthApprox();
                            if (d < bestDist) {
                                best = npc;
                                bestDist = d;
                            }
                        }
                    }
                    j["done"] = best != NULL;
                    if (best) {
                        j["npc"] = std::string(NpcToUniqueNameList[best].ToChar());
                        best->GetEM(false)->OnDamage(best, player, 5000.f, oETypeDamage::oEDamageType_Edge, best->GetPositionWorld());
                        j["hpAfter"] = best->GetAttribute(NPC_ATR_HITPOINTS);
                    }
                }
                else if (kind == "die") {
                    player->SetAttribute(NPC_ATR_HITPOINTS, 0);
                    player->DoDie(player);
                    j["done"] = true;
                }
                else if (kind == "strong") {
                    DevStrongHero();
                    j["done"] = true;
                }
                else if (kind == "revive") {
                    j["done"] = ReviveStart();
                }
                else if (kind == "untouchable") {
                    // the mark a hero has while it talks
                    player->aiscriptvars[GetAivIndex("AIV_INVINCIBLE", 4)] = p[3].get<int>();
                    j["done"] = true;
                }
                else if (kind == "say") {
                    // what a watcher gets of a dialog: "START", "END" or the name of a spoken line
                    json d;
                    d["type"] = name == "START" ? DIALOG_START : name == "END" ? DIALOG_END : DIALOG_LINE;
                    if (name == "START") {
                        auto at = player->GetPositionWorld();
                        d["npc"] = "Test";
                        d["talker"] = std::string(MyNickname.ToChar());
                        d["talkerPos"] = DialogVec(at);
                        d["npcPos"] = DialogVec(at + zVEC3(200, 0, 0));
                    }
                    else if (name != "END") {
                        std::string text, wav;
                        DialogLookupOU(name, text, wav);
                        d["ou"] = name;
                        d["speaker"] = "Test";
                        d["text"] = text;
                        d["wav"] = wav;
                    }
                    DialogSend(d);
                    j["done"] = true;
                }
                else if (kind == "talk") {
                    // like a player with the action key: focus, the hero's own actions (with our hook),
                    // then the talk perception; the NPC's scripts do the rest. "talks" opens the menu itself.
                    // 1.5 m from the NPC on the side where we are; value 1: on the other side.
                    bool behind = p[3].get<int>() != 0;
                    auto npc = ProbeFindNpc(name);
                    j["done"] = npc != NULL;
                    if (npc && !IsPlayerTalkingWithAnybody()) {    // so a second try does no harm
                        auto p = npc->GetPositionWorld();
                        player->SetCollDet(FALSE);
                        auto side = player->GetPositionWorld() - p;
                        side[1] = 0;
                        float len = side.LengthApprox();
                        side = len > 1.f ? side * ((behind ? -150.f : 150.f) / len) : zVEC3(150.f, 0, 0);
                        player->SetPositionWorld(p + side + zVEC3(0, 30.f, 0));
                        player->SetCollDet(TRUE);
                        player->SetHeadingAtWorld(p - player->GetPositionWorld());
                        player->SetFocusVob(npc);
                        if (player->human_ai) {
                            player->human_ai->StandActions();
                        }
                        j["assess"] = npc->AssessTalk_S(player);
                    }
                }
                else if (kind == "goto") {
                    // stand value cm beside an NPC, or where its routine puts it while it is not in the world;
                    // or at a waypoint
                    auto npc = ProbeFindNpc(name);
                    auto wp = npc ? NULL : ogame->GetGameWorld()->wayNet->GetWaypoint(zSTRING(name.c_str()));
                    j["done"] = npc != NULL || wp != NULL;
                    if (wp) {
                        player->SetCollDet(FALSE);
                        player->SetPositionWorld(wp->GetPositionWorld() + zVEC3(0, 40.f, 0));
                        player->SetCollDet(TRUE);
                    }
                    if (npc) {
                        auto at = npc->vobLeafList.GetNum() > 0 ? npc->GetPositionWorld() : rtnMan->GetRoutinePos(npc);
                        player->SetCollDet(FALSE);
                        player->SetPositionWorld(at + zVEC3((float)p[3].get<int>(), 40.f, 0));
                        player->SetCollDet(TRUE);
                        j["at"] = { (int)at[0], (int)at[1], (int)at[2] };
                        j["inWorld"] = npc->vobLeafList.GetNum() > 0;
                    }
                }
                else if (kind == "info") {
                    // name "DIA_..._INFO|NPC_INSTANCE": run what a dialog option does, without the dialog
                    auto bar = name.find('|');
                    auto npc = bar == std::string::npos ? NULL : ProbeFindNpc(name.substr(bar + 1));
                    int func = parser->GetIndex(zSTRING(name.substr(0, bar).c_str()));
                    j["done"] = npc && func > 0;
                    if (npc && func > 0) {
                        j["at"] = AutoTestPos(npc);
                        parser->SetInstance("SELF", npc);
                        parser->SetInstance("OTHER", player);
                        parser->SetInstance("HERO", player);
                        NpcShareTestDialog = true;
                        NpcShareLoop();       // as in the frames before a real option is picked
                        parser->CallFunc(func);
                        NpcShareTestDialog = false;
                    }
                }
                else if (kind == "changelevel") {
                    // name "World.zen|START_WAYPOINT": what walking into a level change trigger does
                    auto bar = name.find('|');
                    j["done"] = bar != std::string::npos;
                    if (bar != std::string::npos) {
                        ogame->TriggerChangeLevel(zSTRING(name.substr(0, bar).c_str()), zSTRING(name.substr(bar + 1).c_str()));
                    }
                }
                else if (kind == "chapter") {
                    // the script function that starts a chapter (Lord Hagen's dialog calls it for chapter 2)
                    int index = parser->GetIndex("B_KAPITELWECHSEL");
                    if (index >= 0) {
                        parser->CallFunc(index, p[3].get<int>(), 1 /* NEWWORLD_ZEN */);
                    }
                    j["done"] = index >= 0;
                }
                else if (kind == "sleep") {
                    // the script function behind the bed menu ("sleep until evening" = PC_Sleep(20))
                    int index = parser->GetIndex("PC_SLEEP");
                    int d, h, m;
                    ogame->GetTime(d, h, m);
                    json from = { d, h, m };
                    if (index >= 0) {
                        parser->SetInstance("SELF", player);
                        parser->SetInstance("HERO", player);
                        parser->CallFunc(index, p[3].get<int>());
                    }
                    ogame->GetTime(d, h, m);
                    j["time"] = { { "from", from }, { "to", { d, h, m } } };
                    j["done"] = index >= 0;
                }
                else if (kind == "settime") {
                    j["time"] = TimeSetForTest(p[3].get<int>());
                    j["done"] = true;
                }
                else if (kind == "chestTake" || kind == "doorToggle" || kind == "unlock") {
                    j["world"] = WorldPokeForTest(kind);
                }
                else if (kind == "spawn") {
                    // an extra NPC of that instance 3 m in front of the hero, in this copy only
                    int index = parser->GetIndex(zSTRING(name.c_str()));
                    auto p = player->GetPositionWorld();
                    auto npc = index >= 0 ? ogame->spawnman->SummonNpc(index, zVEC3(p[0] + 300, p[1], p[2]), 0.f) : NULL;
                    j["done"] = npc != NULL;
                }
                else if (kind == "kill") {
                    // like another NPC killing them: every NPC of that instance within 30 m dies
                    int killed = 0;
                    auto want = ProbeUpper(name);
                    for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
                        auto npc = node->data;
                        if (npc && npc != player && !npc->IsDead() && ProbeUpper(npc->GetInstanceName().ToChar()) == want
                            && (npc->GetPositionWorld() - player->GetPositionWorld()).LengthApprox() < 3000) {
                            npc->SetAttribute(NPC_ATR_HITPOINTS, 0);
                            npc->DoDie(npc);
                            killed++;
                        }
                    }
                    j["done"] = killed > 0;
                    j["killed"] = killed;
                }
                else if (kind == "xp") {
                    // like a dialog reward: the game's B_GivePlayerXP
                    int index = parser->GetIndex(zSTRING("B_GIVEPLAYERXP"));
                    j["done"] = index >= 0;
                    if (index >= 0) {
                        parser->CallFunc(index, p[3].get<int>());
                    }
                    j["xpNow"] = (long long)player->experience_points;
                }
                else if (kind == "item") {
                    int index = parser->GetIndex(zSTRING(name.c_str()));
                    j["done"] = index >= 0;
                    if (index >= 0) {
                        player->CreateItems(index, p[3].get<int>());
                    }
                }
                else if (kind == "int") {
                    auto sym = parser->GetSymbol(zSTRING(name.c_str()));
                    j["done"] = sym != NULL;
                    if (sym) {
                        sym->single_intdata = p[3].get<int>();
                        j["value"] = p[3].get<int>();
                    }
                }
                AutoTestWrite(j);
            }
        }
    }
}
