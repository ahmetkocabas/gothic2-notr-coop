namespace GOTHIC_ENGINE {
    // Shared dialogs: when one player talks to an NPC, the others can join and watch it.
    //
    // The talker's copy sends DIALOG_START (which NPC), every spoken line (DIALOG_LINE: who speaks,
    // which output unit) and DIALOG_END. The others get a chat message; with the join key (or
    // automatically within a range) they are moved next to the NPC, held still, and every line is
    // played on their copy of the speaker, with its sound and subtitle. Only the talker picks the
    // options; the results reach everybody through story sync (StorySync.cpp).
    //
    // EXPERIMENTAL, off by default until a two-player test with people (bots cannot open dialogs
    // while a client is connected). Config: "dialogJoin": "off" (default) | "key" | "auto";
    // "dialogJoinKey": "KEY_F6";
    // "dialogJoinRange": 4000 (cm, for "auto").

    static bool DialogConfigRead = false;
    static std::string DialogJoinMode = "off";
    static int DialogJoinKey = KEY_F6;
    static int DialogJoinRange = 4000;

    // talker side
    static bool DialogOwnOpen = false;
    static oCNpc* DialogOwnNpc = NULL;
    static void* DialogLastMsg = NULL;

    // watcher side
    struct RemoteDialog { std::string talker; std::string npc; bool active; bool joined; };
    static RemoteDialog DialogRemote = { "", "", false, false };

    static void DialogTestLog(json j) {
        if (AutoTestEnabled) {
            AutoTestWrite(j);
        }
    }

    static void DialogReadConfig() {
        DialogConfigRead = true;
        DialogJoinMode = CoopConfig.value("dialogJoin", std::string("off"));
        DialogJoinRange = CoopConfig.value("dialogJoinRange", 4000);
        if (CoopConfig.contains("dialogJoinKey")) {
            DialogJoinKey = ReadConfigKey("dialogJoinKey", "KEY_F6");
        }
    }

    static std::string DialogNpcName(oCNpc* npc) {
        if (!npc) {
            return "";
        }
        if (npc == player) {
            return "PLAYER";
        }
        if (NpcToUniqueNameList.count(npc)) {
            return std::string(NpcToUniqueNameList[npc].ToChar());
        }
        return "";
    }

    static oCNpc* DialogFindNpc(const std::string& uniqueName) {
        auto key = string(uniqueName.c_str());
        if (UniqueNameToNpcList.count(key)) {
            return UniqueNameToNpcList[key];
        }
        return NULL;
    }

    static void DialogSend(json j) {
        j["id"] = std::string(MyselfId.ToChar());
        ReadyToSendJsons.enqueue(j);
    }

    // Called from the oCNpc::EV_Output hook (Hooks.cpp) for every line the engine plays.
    void DialogOnOutput(oCNpc* speaker, oCMsgConversation* msg) {
        if (!DialogOwnOpen || !msg || msg == DialogLastMsg || (!ServerThread && !ClientThread)) {
            return;
        }
        DialogLastMsg = msg;   // EV_Output runs every frame until the line is done: send it once
        json j;
        j["type"] = DIALOG_LINE;
        j["speaker"] = DialogNpcName(speaker);
        j["name"] = std::string(msg->name.ToChar());
        j["text"] = std::string(msg->text.ToChar());
        DialogSend(j);

        json t = j;
        t["event"] = "dialog_line_sent";
        DialogTestLog(t);
    }

    static void DialogJoin() {
        auto npc = DialogFindNpc(DialogRemote.npc);
        json t;
        t["event"] = "dialog_joined";
        t["npc"] = DialogRemote.npc;
        t["found"] = npc != NULL;
        if (npc) {
            auto p = npc->GetPositionWorld();
            auto me = player->GetPositionWorld();
            auto dir = me - p;
            float len = dir.LengthApprox();
            if (len > 1.f) {
                dir = dir * (200.f / len);    // stay on our side of the NPC, 2 m away
            }
            else {
                dir = zVEC3(200.f, 0, 0);
            }
            player->SetCollDet(FALSE);
            player->SetPositionWorld(zVEC3(p[0] + dir[0], p[1] + 50.f, p[2] + dir[2]));
            player->SetCollDet(TRUE);
            player->SetHeadingAtWorld(npc->GetPositionWorld() - player->GetPositionWorld());
            player->SetMovLock(TRUE);
        }
        DialogRemote.joined = true;
        DialogTestLog(t);
    }

    static void DialogLeave() {
        if (DialogRemote.joined && player) {
            player->SetMovLock(FALSE);
        }
        DialogRemote = { "", "", false, false };
    }

    void DialogShareLoop() {
        if (!DialogConfigRead) {
            DialogReadConfig();
        }
        if (DialogJoinMode == "off" || (!ServerThread && !ClientThread) || !player || IsLoadingLevel) {
            return;
        }

        // talker side: tell the others when our dialog opens and closes
        auto& infoMan = oCInformationManager::GetInformationManager();
        bool open = !infoMan.HasFinished() && infoMan.Npc && infoMan.Npc != player;
        if (open && !DialogOwnOpen) {
            auto name = DialogNpcName(infoMan.Npc);
            if (!name.empty()) {
                DialogOwnOpen = true;
                DialogOwnNpc = infoMan.Npc;
                json j;
                j["type"] = DIALOG_START;
                j["npc"] = name;
                DialogSend(j);
                json t = j;
                t["event"] = "dialog_start_sent";
                DialogTestLog(t);
            }
        }
        else if (!open && DialogOwnOpen) {
            DialogOwnOpen = false;
            DialogOwnNpc = NULL;
            DialogLastMsg = NULL;
            json j;
            j["type"] = DIALOG_END;
            DialogSend(j);
            json t;
            t["event"] = "dialog_end_sent";
            DialogTestLog(t);
        }

        // watcher side: join on the key, or automatically when close enough
        if (DialogRemote.active && !DialogRemote.joined && !open) {
            bool join = DialogJoinMode == "key" && zinput->KeyToggled(DialogJoinKey);
            if (DialogJoinMode == "auto") {
                auto npc = DialogFindNpc(DialogRemote.npc);
                join = npc && (npc->GetPositionWorld() - player->GetPositionWorld()).LengthApprox() < DialogJoinRange;
            }
            if (join) {
                DialogJoin();
            }
        }
        if (DialogRemote.joined) {
            player->SetMovLock(TRUE);   // keep still while watching
        }
    }

    // test hook: join without the key (autotest "joinDialogs": true)
    void DialogJoinNowForTest() {
        if (DialogRemote.active && !DialogRemote.joined) {
            DialogJoin();
        }
    }

    // Called on the main thread from ProcessCoopPacket for DIALOG_* packets of other players.
    void DialogShareApply(json& e) {
        if (!DialogConfigRead) {
            DialogReadConfig();
        }
        if (DialogJoinMode == "off") {
            return;
        }
        auto type = e["type"].get<int>();
        auto from = e.value("id", std::string(""));

        if (type == DIALOG_START) {
            DialogRemote = { from, e.value("npc", std::string("")), true, false };
            if (DialogJoinMode == "key") {
                ChatLog(string::Combine("%s is talking to %s. Press the join key (F6) to watch.",
                    string(from.c_str()), string(DialogRemote.npc.c_str())));
            }
            json t;
            t["event"] = "dialog_start_received";
            t["from"] = from;
            t["npc"] = DialogRemote.npc;
            DialogTestLog(t);
        }
        else if (type == DIALOG_END) {
            json t;
            t["event"] = "dialog_end_received";
            t["joined"] = DialogRemote.joined;
            DialogTestLog(t);
            DialogLeave();
        }
        else if (type == DIALOG_LINE) {
            json t;
            t["event"] = "dialog_line_received";
            t["name"] = e.value("name", std::string(""));
            t["joined"] = DialogRemote.joined;
            if (DialogRemote.joined) {
                // the talker's own lines are spoken by its body here; NPC lines by our copy of the NPC
                auto speakerName = e.value("speaker", std::string(""));
                oCNpc* speaker = NULL;
                if (speakerName == "PLAYER") {
                    auto key = string(from.c_str());
                    speaker = PlayerNameToNpc.count(key) ? PlayerNameToNpc[key] : NULL;
                }
                else {
                    speaker = DialogFindNpc(speakerName);
                }
                t["speakerFound"] = speaker != NULL;
                if (speaker) {
                    auto msg = new oCMsgConversation(oCMsgConversation::EV_OUTPUT, zSTRING(e.value("name", std::string("")).c_str()));
                    msg->target = player;
                    speaker->GetEM()->OnMessage(msg, speaker);
                    t["played"] = true;
                }
            }
            DialogTestLog(t);
        }
    }
}
