namespace GOTHIC_ENGINE {
    // Automated test bot. Off unless GothicCoopConfig.json has an "autotest" object:
    //   "autotest": { "role": "server" | "client",
    //                 "startAfterMs": 8000,      // after the world is loaded
    //                 "reportEveryMs": 1000,
    //                 "teleports": [ [40000, 600, 0, 0], ... ] }  // at ms after world load, move by dx,dy,dz;
    //                 [ms, 0, 0, 0] = back to before the last teleport; 5th value 1 = hold there;
    //                 6th value 1 = dx,dy,dz is an absolute position. Story probes: StoryProbe.cpp
    // Writes one JSON object per line to GothicCoopTest.log next to the exe.
    // It calls the same StartCoopServer/StartCoopClient as the F1/F2 keys.

    // StoryProbe.cpp (included after this file)
    static void StoryProbeReadConfig(json& c);
    void StoryProbeLoop(long long elapsed, bool sessionStarted);
    static json StoryNearNpcs();
    static json StoryNearFriends();
    static std::string ProbeActiveAni(oCNpc* npc);
    static int ProbeNearRadiusValue();

    static bool AutoTestEnabled = false;
    static bool AutoTestConfigRead = false;
    static std::string AutoTestRole;
    static long long AutoTestStartAfterMs = 8000;
    static long long AutoTestReportEveryMs = 1000;
    static long long AutoTestWorldMs = 0;
    static long long AutoTestLastReportMs = 0;
    static bool AutoTestSessionStarted = false;
    static long long AutoTestLastDialogExitMs = -100000;
    static std::vector<std::array<float, 6>> AutoTestTeleports;
    static zVEC3 AutoTestBeforeTeleport;
    static bool AutoTestHolding = false;
    static zVEC3 AutoTestHoldPos;
    static size_t AutoTestNextTeleport = 0;
    static std::string AutoTestLogPath;
    static int AutoTestLoadSave = 0;          // "loadSave": slot to load right after the start
    static bool AutoTestSaveLoaded = false;
    static bool AutoTestJoinDialogs = false;   // "joinDialogs": true joins every remote dialog
    static bool AutoTestDevTour = false;       // "devMenuTour": true (DevMenu.cpp)
    void DevMenuTourForTest();
    void DialogJoinNowForTest();               // DialogShare.cpp
    static int AutoTestFrames = 0;

    static void AutoTestWrite(json& j) {
        j["t"] = CurrentMs - AutoTestWorldMs;
        j["wall"] = CurrentMs; // same clock for every copy on one PC
        j["nick"] = std::string(MyNickname.ToChar());
        j["role"] = AutoTestRole;
        std::ofstream f(AutoTestLogPath, std::ios_base::app | std::ios_base::out);
        f << j.dump(-1, ' ', false, json::error_handler_t::replace) << "\n";
    }

    static json AutoTestPos(zCVob* npc) {
        auto p = npc->GetPositionWorld();
        return json::array({ (int)p[0], (int)p[1], (int)p[2] });
    }

    static void AutoTestReadConfig() {
        AutoTestConfigRead = true;
        if (!CoopConfig.contains("autotest")) {
            return;
        }

        auto& c = CoopConfig["autotest"];
        AutoTestRole = c.value("role", std::string(""));
        // "manual": a person plays; the bot only logs state (no dialog exit, no auto start, no teleports)
        if (AutoTestRole != "server" && AutoTestRole != "client" && AutoTestRole != "manual") {
            return;
        }

        AutoTestLogPath = std::string(GothicExeFolderPath) + "\\GothicCoopTest.log";
        // a malformed test config must not take the game down: report it and leave the bot off
        try {
            AutoTestStartAfterMs = c.value("startAfterMs", 8000);
            AutoTestReportEveryMs = c.value("reportEveryMs", 1000);
            AutoTestLoadSave = c.value("loadSave", 0);
            AutoTestJoinDialogs = c.value("joinDialogs", false);
            AutoTestDevTour = c.value("devMenuTour", false);
            if (c.contains("teleports")) {
                for (auto& tp : c["teleports"]) {
                    AutoTestTeleports.push_back({ tp[0].get<float>(), tp[1].get<float>(), tp[2].get<float>(), tp[3].get<float>(), tp.size() > 4 ? tp[4].get<float>() : 0.f, tp.size() > 5 ? tp[5].get<float>() : 0.f });
                }
            }
            StoryProbeReadConfig(c);
        }
        catch (std::exception& ex) {
            std::ofstream f(AutoTestLogPath, std::ios_base::app | std::ios_base::out);
            json j;
            j["event"] = "autotest_config_error";
            j["error"] = ex.what();
            f << j.dump(-1, ' ', false, json::error_handler_t::replace) << "\n";
            ChatLog("(Gothic Coop) autotest config error, bot is off");
            return;
        }
        AutoTestEnabled = true;
    }

    // Frame profiler for the test log: Game_Loop calls AutoTestMark after each part;
    // a part over 200 ms, or a gap between two Game_Loop calls over 500 ms, is logged.
    static long long AutoTestLastMarkMs = 0;
    static long long AutoTestLastFrameMs = 0;

    void AutoTestMark(const char* part) {
        if (!AutoTestConfigRead) {
            AutoTestReadConfig();
        }
        if (!AutoTestEnabled) {
            return;
        }

        long long now = GetCurrentMs();
        if (part == NULL) {
            DiagLoopTick();
            if (AutoTestLastFrameMs && now - AutoTestLastFrameMs > 500 && AutoTestWorldMs) {
                json j; j["event"] = "slow_frame"; j["gapMs"] = now - AutoTestLastFrameMs;
                AutoTestWrite(j);
            }
            AutoTestLastFrameMs = now;
        }
        else if (now - AutoTestLastMarkMs > 200 && AutoTestWorldMs) {
            json j; j["event"] = "slow_part"; j["part"] = part; j["ms"] = now - AutoTestLastMarkMs;
            AutoTestWrite(j);
        }
        AutoTestLastMarkMs = now;
    }

    void AutoTestLoop() {
        if (!AutoTestConfigRead) {
            AutoTestReadConfig();
        }

        if (!AutoTestEnabled || !player || !ogame) {
            return;
        }

        if (AutoTestWorldMs == 0) {
            AutoTestWorldMs = CurrentMs;
            json j;
            j["event"] = "world_loaded";
            j["world"] = std::string(ogame->GetGameWorld()->GetWorldFilename().ToChar());
            j["me"] = AutoTestPos(player);
            j["broadcastDistance"] = BROADCAST_DISTANCE;
            j["spawnInsertRange"] = oCSpawnManager::GetInsertRange();
            j["spawnRemoveRange"] = oCSpawnManager::GetRemoveRange();
            AutoTestWrite(j);
        }

        // a save made after the opening talk, so tests do not wait for Xardas
        if (AutoTestLoadSave > 0 && !AutoTestSaveLoaded) {
            AutoTestSaveLoaded = true;
            json j;
            j["event"] = "save_loading";
            j["slot"] = AutoTestLoadSave;
            AutoTestWrite(j);
            ogame->LoadSavegame(AutoTestLoadSave, TRUE);
            json k;
            k["event"] = "save_loaded";
            k["slot"] = AutoTestLoadSave;
            k["me"] = AutoTestPos(player);
            AutoTestWrite(k);
            AutoTestWorldMs = CurrentMs = GetCurrentMs();
            return;
        }
        AutoTestFrames++;

        auto elapsed = CurrentMs - AutoTestWorldMs;

        // A new game opens with Xardas talking to the hero. Players finish it before pressing
        // F1/F2; the bot ends it the same way the dialog's own end does.
        auto& infoMan = oCInformationManager::GetInformationManager();
        bool manual = AutoTestRole == "manual";
        if (manual && !AutoTestSessionStarted && (ServerThread || ClientThread)) {
            AutoTestSessionStarted = true;
            json j;
            j["event"] = "session_started";
            j["by"] = ServerThread ? "F1" : "F2";
            AutoTestWrite(j);
        }

        if (!manual && !AutoTestSessionStarted && !infoMan.HasFinished() && elapsed - AutoTestLastDialogExitMs >= 1000) {
            AutoTestLastDialogExitMs = elapsed;
            infoMan.Exit();
            json j;
            j["event"] = "dialog_exit";
            AutoTestWrite(j);
        }

        if (!manual && !AutoTestSessionStarted && elapsed >= AutoTestStartAfterMs && !ServerThread && !ClientThread
            && infoMan.HasFinished()) {
            AutoTestSessionStarted = true;
            if (AutoTestRole == "server") {
                StartCoopServer();
            }
            else {
                StartCoopClient();
            }

            json j;
            j["event"] = "session_started";
            AutoTestWrite(j);
        }

        if (!manual && AutoTestSessionStarted && AutoTestNextTeleport < AutoTestTeleports.size()
            && elapsed >= (long long)AutoTestTeleports[AutoTestNextTeleport][0]) {
            auto& tp = AutoTestTeleports[AutoTestNextTeleport++];
            auto p = player->GetPositionWorld();
            // [ms, 0, 0, 0] goes back to where the previous teleport started
            // a sixth value of 1 makes dx,dy,dz an absolute position
            zVEC3 target = tp[5] != 0 ? zVEC3(tp[1], tp[2], tp[3])
                : (tp[1] == 0 && tp[2] == 0 && tp[3] == 0)
                ? AutoTestBeforeTeleport
                : zVEC3(p[0] + tp[1], p[1] + tp[2], p[2] + tp[3]);
            AutoTestBeforeTeleport = p;
            // a fifth value of 1 holds the hero there (no falling) until the next teleport
            AutoTestHolding = tp[4] != 0;
            AutoTestHoldPos = target;
            // without collision detection, or walls push the hero back to where it was
            player->SetCollDet(FALSE);
            player->SetPositionWorld(target);
            player->SetCollDet(TRUE);

            json j;
            j["event"] = "teleport";
            j["me"] = AutoTestPos(player);
            AutoTestWrite(j);
        }

        StoryProbeLoop(elapsed, AutoTestSessionStarted);
        if (AutoTestJoinDialogs) {
            DialogJoinNowForTest();
        }
        if (AutoTestDevTour && elapsed > 5000) {
            DevMenuTourForTest();
        }

        if (AutoTestHolding) {
            player->SetCollDet(FALSE);
            player->SetPositionWorld(AutoTestHoldPos);
            player->SetCollDet(TRUE);
        }

        if (elapsed - AutoTestLastReportMs >= AutoTestReportEveryMs) {
            AutoTestLastReportMs = elapsed;

            json j;
            j["event"] = "state";
            j["session"] = ServerThread ? "server" : (ClientThread ? "client" : "none");
            j["paused"] = IsCoopPaused;
            j["ping"] = CurrentPing;
            j["me"] = AutoTestPos(player);
            j["hp"] = player->GetAttribute(NPC_ATR_HITPOINTS);
            j["xp"] = (long long)player->experience_points;
            j["untouchable"] = player->aiscriptvars[GetAivIndex("AIV_INVINCIBLE", 4)];
            if (CoopConfig["autotest"].contains("watch")) {
                json watch = json::object();
                for (auto& w : CoopConfig["autotest"]["watch"]) {
                    auto unique = w.get<std::string>();
                    if (UniqueNameToNpcList.count(unique.c_str())) {
                        auto npc = UniqueNameToNpcList[unique.c_str()];
                        watch[unique] = { { "hp", npc->GetAttribute(NPC_ATR_HITPOINTS) }, { "p", AutoTestPos(npc) },
                            { "inWorld", npc->vobLeafList.GetNum() > 0 }, { "synced", SyncNpcs.count(unique.c_str()) > 0 },
                            { "state", std::string(npc->state.curState.name.ToChar()) }, { "party", npc->aiscriptvars[GetAivIndex("AIV_PARTYMEMBER", 15)] },
                            { "rtn", npc->daily_routine > 0 ? std::string(parser->GetSymbol(npc->daily_routine)->name.ToChar()) : std::string("") },
                            { "enemy", npc->enemy ? std::string(npc->enemy->GetObjectName().ToChar()) : std::string("") } };
                        // who it is walking to
                        auto em = npc->GetEM();
                        if (CoopConfig["autotest"].value("watchMore", false)) {
                            json all = json::array();
                            for (int m = 0; m < em->messageList.GetNum(); m++) {
                                auto msg = em->messageList[m];
                                all.push_back(std::string(msg->_GetClassDef()->className.ToChar()) + ":" + std::to_string(msg->subType));
                            }
                            watch[unique]["msgs"] = all;
                            watch[unique]["phase"] = npc->state.curState.phase;
                            watch[unique]["next"] = npc->state.nextState.valid;
                            watch[unique]["sleep"] = (int)npc->sleepingMode;
                            watch[unique]["bs"] = npc->GetBodyState();
                            watch[unique]["ani"] = ProbeActiveAni(npc);
                            for (auto& pn : PlayerNpcs) {
                                watch[unique]["body"] = { { "p", AutoTestPos(pn.first) }, { "hp", pn.first->GetAttribute(NPC_ATR_HITPOINTS) }, { "inWorld", pn.first->vobLeafList.GetNum() > 0 } };
                            }
                        }
                        for (int m = 0; m < em->messageList.GetNum(); m++) {
                            auto move = dynamic_cast<oCMsgMovement*>(em->messageList[m]);
                            if (move && move->targetVob) {
                                watch[unique]["goal"] = std::string(move->targetVob->GetObjectName().ToChar());
                                auto goal = zDYNAMIC_CAST<oCNpc>(move->targetVob);
                                if (goal) {
                                    watch[unique]["goal"] = goal == player ? std::string("me") : PlayerNpcs.count(goal) ? std::string(PlayerNpcs[goal].ToChar()) : watch[unique]["goal"].get<std::string>();
                                }
                            }
                        }
                        if (npc->enemy == player || PlayerNpcs.count(npc->enemy)) {
                            // why it does or does not strike
                            json msgs = json::array();
                            for (int m = 0; m < em->messageList.GetNum(); m++) {
                                msgs.push_back(std::string(em->messageList[m]->_GetClassDef()->className.ToChar()) + ":" + std::to_string(em->messageList[m]->subType));
                            }
                            watch[unique]["fight"] = { { "msgs", msgs }, { "targetInvincible", npc->enemy->aiscriptvars[GetAivIndex("AIV_INVINCIBLE", 4)] },
                                { "dist", (int)npc->GetDistanceToVob(*npc->enemy) }, { "wmode", npc->GetWeaponMode() }, { "targetState", std::string(npc->enemy->state.curState.name.ToChar()) },
                                { "targetHp", npc->enemy->GetAttribute(NPC_ATR_HITPOINTS) } };
                            watch[unique]["enemy"] = npc->enemy == player ? std::string("me") : std::string(PlayerNpcs[npc->enemy].ToChar());
                        }
                    }
                }
                j["watch"] = watch;
            }
            { int td, th, tm; ogame->GetTime(td, th, tm); j["time"] = { td, th, tm }; }
            j["world"] = std::string(ogame->GetGameWorld()->GetWorldFilename().ToChar());
            {
                int npcs = 0;
                for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
                    npcs++;
                }
                j["worldNpcs"] = npcs;
            }
            if (CoopConfig["autotest"].value("watchMore", false)) {
                // where the engine thinks we are: it puts NPCs into the world around the camera
                auto cam = ogame->GetCameraVob();
                auto at = ogame->spawnman->camPos;
                j["camera"] = cam ? AutoTestPos(cam) : json();
                j["spawnAround"] = { (int)at[0], (int)at[1], (int)at[2] };
            }
            j["talking"] = IsPlayerTalkingWithAnybody();
            j["guild"] = { player->guild, player->GetTrueGuild() };
            j["syncNpcs"] = (int)SyncNpcs.size();
            j["broadcastNpcs"] = (int)BroadcastNpcs.size();
            j["fps"] = (int)(AutoTestFrames * 1000 / (AutoTestReportEveryMs > 0 ? AutoTestReportEveryMs : 1000));
            j["sendQueue"] = ReadyToSendJsons.size();
            AutoTestFrames = 0;

            json players = json::array();
            for (auto& pn : PlayerNpcs) {
                json pj;
                pj["name"] = std::string(pn.second.ToChar());
                pj["pos"] = AutoTestPos(pn.first);
                pj["hp"] = pn.first->GetAttribute(NPC_ATR_HITPOINTS);
                players.push_back(pj);
            }
            j["players"] = players;
            if (ProbeNearRadiusValue() > 0) {
                j["near"] = StoryNearNpcs();
                if (ServerThread) {
                    j["nearFriend"] = StoryNearFriends();
                }
            }
            AutoTestWrite(j);
        }
    }
}
