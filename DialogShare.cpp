namespace GOTHIC_ENGINE {
    // Shared dialogs: when one player talks to an NPC, the others can watch the same dialog.
    //
    // The talker's game sends DIALOG_START (NPC name and position, the talker's position), every
    // line spoken by the NPC or by the talker (DIALOG_LINE: speaker name, subtitle text and sound
    // file, looked up in the game's output-unit library), the option list whenever the menu is
    // open (DIALOG_CHOICES) and DIALOG_END. A watcher draws the subtitles and the options on its
    // own screen and plays the sound, wherever its copy of the NPC is. Joining (F6) moves the
    // watcher next to the talker; the watcher can still move and look around. Only the talker
    // picks; the results reach everybody through story sync (StorySync.cpp).
    //
    // Tested by people both ways (2026-12-13). Config: "dialogJoin": "key" (default) | "auto" | "off";
    // "dialogJoinKey": "KEY_F6"; "dialogJoinRange": 4000 (cm, for "auto": watch without moving).

    static bool DialogConfigRead = false;
    static std::string DialogJoinMode = "key";
    static int DialogJoinKey = KEY_F6;
    static int DialogJoinRange = 4000;

    // talker side
    static bool DialogOwnOpen = false;
    static oCNpc* DialogOwnNpc = NULL;
    static void* DialogLastMsg = NULL;
    static std::string DialogLastChoices;
    static bool DialogResendPending = false;
    static long long DialogResendAtMs = 0;

    // watcher side
    struct RemoteDialog {
        bool active = false;
        bool joined = false;
        bool watching = false;
        std::string talker;
        std::string npcName;
        zVEC3 npcPos;
        zVEC3 talkerPos;
        std::string lineSpeaker;
        std::string lineText;
        std::string lineWav;
        long long lineUntilMs = 0;
        std::vector<std::string> choices;
    };
    static RemoteDialog DialogRemote;
    static std::vector<zCSoundFX*> DialogSounds;
    static int DialogSoundHandle = -1;   // the line playing now; stopped when the talker moves on

    static void DialogStopLine() {
        if (DialogSoundHandle >= 0 && zsound) {
            zsound->StopSound(DialogSoundHandle);
        }
        DialogSoundHandle = -1;
    }

    static void DialogTestLog(json j) {
        if (AutoTestEnabled) {
            AutoTestWrite(j);
        }
    }

    // plays the sound of the line shown now; false if it could not be played
    static bool DialogPlayLine() {
        DialogStopLine();   // never two lines at once
        if (DialogRemote.lineWav.empty() || !zsound) {
            return false;
        }
        auto sfx = zsound->LoadSoundFX(zSTRING(DialogRemote.lineWav.c_str()));
        if (!sfx) {
            return false;
        }
        DialogSoundHandle = zsound->PlaySound(sfx, 0);
        DialogSounds.push_back(sfx);
        return DialogSoundHandle >= 0;
    }

    static void DialogReadConfig() {
        DialogConfigRead = true;
        DialogJoinMode = CoopConfig.value("dialogJoin", std::string("key"));
        DialogJoinRange = CoopConfig.value("dialogJoinRange", 4000);
        if (CoopConfig.contains("dialogJoinKey")) {
            DialogJoinKey = ReadConfigKey("dialogJoinKey", "KEY_F6");
        }
    }

    static json DialogVec(const zVEC3& v) {
        return json::array({ (int)v[0], (int)v[1], (int)v[2] });
    }

    static zVEC3 DialogVecFrom(const json& j) {
        if (!j.is_array() || j.size() < 3) {
            return zVEC3(0, 0, 0);
        }
        return zVEC3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
    }

    static void DialogSend(json j) {
        j["id"] = std::string(MyselfId.ToChar());
        ReadyToSendJsons.enqueue(j);
    }

    // Subtitle text and sound file of an output unit, e.g. "DIA_Lothar_Hallo_01_00".
    static void DialogLookupOU(const std::string& ou, std::string& text, std::string& wav) {
        text.clear();
        wav.clear();
        auto csMan = ogame ? ogame->GetCutsceneManager() : NULL;
        if (!csMan) {
            return;
        }
        zSTRING name(ou.c_str());
        int index = csMan->LibValidateOU(name);
        if (index < 0) {
            return;
        }
        auto block = csMan->LibGet(index);
        if (!block || block->GetNumOfChilds() < 1) {
            return;
        }
        auto atomic = dynamic_cast<zCCSAtomicBlock*>(block->GetChild(0));
        auto msg = atomic ? dynamic_cast<oCMsgConversation*>(atomic->command) : NULL;
        if (msg) {
            text = msg->text.ToChar();
            wav = msg->name.ToChar();
        }
    }

    static void DialogSendStart() {
        json j;
        j["type"] = DIALOG_START;
        j["npc"] = std::string(DialogOwnNpc->GetName(0).ToChar());
        j["npcPos"] = DialogVec(DialogOwnNpc->GetPositionWorld());
        j["talkerPos"] = DialogVec(player->GetPositionWorld());
        j["talker"] = std::string(MyNickname.ToChar());
        DialogSend(j);
        json t = j;
        t["event"] = "dialog_start_sent";
        DialogTestLog(t);
    }

    // Called from the oCNpc::EV_Output hook (Hooks.cpp) for every line the engine plays.
    void DialogOnOutput(oCNpc* speaker, oCMsgConversation* msg) {
        if (!DialogOwnOpen || !msg || msg == DialogLastMsg || (!ServerThread && !ClientThread)) {
            return;
        }
        // only the dialog itself: the NPC we talk to and our own hero, not ambient talk nearby
        if (speaker != player && speaker != DialogOwnNpc) {
            return;
        }
        DialogLastMsg = msg;   // EV_Output runs every frame until the line is done: send it once
        std::string ou = msg->name.ToChar();
        std::string text, wav;
        DialogLookupOU(ou, text, wav);

        json j;
        j["type"] = DIALOG_LINE;
        j["ou"] = ou;
        j["speaker"] = speaker == player ? std::string(MyNickname.ToChar()) : std::string(speaker->GetName(0).ToChar());
        j["text"] = text;
        j["wav"] = wav;
        DialogSend(j);

        json t = j;
        t["event"] = "dialog_line_sent";
        DialogTestLog(t);
    }

    // The options the talker sees right now, in menu order.
    static std::vector<std::string> DialogCurrentChoices() {
        std::vector<std::string> items;
        auto& infoMan = oCInformationManager::GetInformationManager();
        if (!infoMan.IsWaitingForSelection) {
            return items;
        }
        if (infoMan.Mode == oCInformationManager::INFO_MGR_MODE_CHOICE && infoMan.Info) {
            for (auto node = infoMan.Info->listChoices.next; node; node = node->next) {
                if (node->data) {
                    items.push_back(node->data->Text.ToChar());
                }
            }
            return items;
        }
        auto im = ogame->GetInfoManager();
        if (!im || !DialogOwnNpc) {
            return items;
        }
        int count = im->GetInfoCountUnimportant(player, DialogOwnNpc);
        for (int i = 0; i < count; i++) {
            auto info = im->GetInfoUnimportant(player, DialogOwnNpc, i);
            if (info) {
                items.push_back(info->pd.description.ToChar());
            }
        }
        return items;
    }

    // Host: a player joined while a dialog may be running; tell it after it is set up.
    void DialogOnPlayerJoined() {
        DialogResendPending = true;
        DialogResendAtMs = CurrentMs + 1500;
    }

    static void DialogStopSounds() {
        DialogStopLine();
        for (auto sfx : DialogSounds) {
            if (sfx) {
                sfx->Release();
            }
        }
        DialogSounds.clear();
    }

    static void DialogJoin() {
        // next to the talker (its position comes from the talker's game; our copy of the NPC may
        // not be loaded here yet), facing the NPC
        auto key = string(DialogRemote.talker.c_str());
        zVEC3 target = DialogRemote.talkerPos;
        // Not the talker's body in our world: beyond 45 m it stays where it was last near us.
        if (SyncNpcs.count(key) && SyncNpcs[key] && SyncNpcs[key]->lastPositionFromServer) {
            auto now = *SyncNpcs[key]->lastPositionFromServer;
            if ((now - DialogRemote.talkerPos).LengthApprox() < 1000) {
                target = now;
            }
        }
        zVEC3 side = DialogRemote.talkerPos - DialogRemote.npcPos;
        float len = side.LengthApprox();
        side = len > 1.f ? side * (150.f / len) : zVEC3(150.f, 0, 0);
        player->SetCollDet(FALSE);
        player->SetPositionWorld(zVEC3(target[0] + side[2], target[1] + 50.f, target[2] - side[0]));
        player->SetCollDet(TRUE);
        player->SetHeadingAtWorld(DialogRemote.npcPos - player->GetPositionWorld());
        DialogRemote.joined = true;
        DialogRemote.watching = true;
        // joined in the middle of a line: hear it too, from its beginning
        if (CurrentMs < DialogRemote.lineUntilMs) {
            DialogPlayLine();
        }

        json t;
        t["event"] = "dialog_joined";
        t["npc"] = DialogRemote.npcName;
        t["at"] = DialogVec(player->GetPositionWorld());
        DialogTestLog(t);
    }

    static void DialogDrawOverlay() {
        auto font = screen->GetFontName();
        screen->SetFont(zSTRING("Font_Old_10_White_Hi.TGA"));
        int y = 6200;
        if (CurrentMs < DialogRemote.lineUntilMs && !DialogRemote.lineText.empty()) {
            screen->SetFontColor(GFX_GOLD);
            screen->PrintCX(y, zSTRING(DialogRemote.lineSpeaker.c_str()));
            screen->SetFontColor(GFX_WHITE);
            screen->PrintCX(y + 250, zSTRING(DialogRemote.lineText.c_str()));
        }
        else if (!DialogRemote.choices.empty()) {
            screen->SetFontColor(GFX_GOLD);
            screen->PrintCX(y - 250 * (int)DialogRemote.choices.size(), zSTRING((DialogRemote.talker + " chooses:").c_str()));
            screen->SetFontColor(GFX_WHITE);
            for (size_t i = 0; i < DialogRemote.choices.size(); i++) {
                screen->PrintCX(y - 250 * ((int)DialogRemote.choices.size() - 1 - (int)i), zSTRING(DialogRemote.choices[i].c_str()));
            }
        }
        screen->SetFont(font);
    }

    void DialogShareLoop() {
        if (!DialogConfigRead) {
            DialogReadConfig();
        }
        if (DialogJoinMode == "off" || (!ServerThread && !ClientThread) || !player || IsLoadingLevel) {
            return;
        }

        // talker side: our own dialog opening, changing options, closing
        auto& infoMan = oCInformationManager::GetInformationManager();
        // the partner is the information manager's NPC; if that is our own hero, the hero's talk partner
        oCNpc* partner = infoMan.Npc && infoMan.Npc != player ? infoMan.Npc : player->talkOther;
        bool open = !infoMan.HasFinished() && partner && partner != player;
        if (open && !DialogOwnOpen) {
            DialogOwnOpen = true;
            DialogOwnNpc = partner;
            DialogLastChoices.clear();
            DialogSendStart();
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
        if (DialogOwnOpen) {
            if (DialogResendPending && CurrentMs >= DialogResendAtMs) {
                DialogResendPending = false;
                DialogSendStart();
                DialogLastChoices.clear();
            }
            auto choices = DialogCurrentChoices();
            std::string joined;
            for (auto& c : choices) {
                joined += c + "\n";
            }
            if (joined != DialogLastChoices) {
                DialogLastChoices = joined;
                json j;
                j["type"] = DIALOG_CHOICES;
                j["items"] = choices;
                DialogSend(j);
                json t = j;
                t["event"] = "dialog_choices_sent";
                DialogTestLog(t);
            }
        }
        else if (DialogResendPending) {
            DialogResendPending = false;
        }

        // watcher side
        if (DialogRemote.active && !DialogRemote.joined && !open) {
            if (DialogJoinMode == "key" && zinput->KeyToggled(DialogJoinKey)) {
                DialogJoin();
            }
            if (DialogJoinMode == "auto") {
                DialogRemote.watching = (DialogRemote.npcPos - player->GetPositionWorld()).LengthApprox() < DialogJoinRange;
            }
        }
        if (DialogRemote.active && DialogRemote.watching && !open) {
            DialogDrawOverlay();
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
        json t;
        t["from"] = from;

        if (type == DIALOG_START) {
            bool wasJoined = DialogRemote.active && DialogRemote.joined && DialogRemote.talker == from;
            DialogRemote = RemoteDialog();
            DialogRemote.active = true;
            DialogRemote.joined = wasJoined;
            DialogRemote.watching = wasJoined;
            DialogRemote.talker = from;
            DialogRemote.npcName = e.value("npc", std::string(""));
            DialogRemote.npcPos = DialogVecFrom(e.value("npcPos", json::array()));
            DialogRemote.talkerPos = DialogVecFrom(e.value("talkerPos", json::array()));
            auto talkerName = e.value("talker", from);
            if (DialogJoinMode == "key" && !wasJoined) {
                ChatLog(string::Combine("%s is talking to %s. Press F6 to watch.",
                    string(talkerName.c_str()), string(DialogRemote.npcName.c_str())));
            }
            t["event"] = "dialog_start_received";
            t["npc"] = DialogRemote.npcName;
        }
        else if (type == DIALOG_END) {
            t["event"] = "dialog_end_received";
            t["joined"] = DialogRemote.joined;
            DialogRemote = RemoteDialog();
            DialogStopSounds();
        }
        else if (type == DIALOG_CHOICES) {
            // the menu opens after the last line: if the talker skipped it, stop it here too
            if (!e.value("items", json::array()).empty()) {
                DialogStopLine();
            }
            DialogRemote.choices.clear();
            for (auto& c : e.value("items", json::array())) {
                DialogRemote.choices.push_back(c.get<std::string>());
            }
            t["event"] = "dialog_choices_received";
            t["count"] = (int)DialogRemote.choices.size();
        }
        else if (type == DIALOG_LINE) {
            auto text = e.value("text", std::string(""));
            DialogRemote.lineSpeaker = e.value("speaker", std::string(""));
            DialogRemote.lineText = text;
            // shown until the next line; long lines stay longer, capped
            DialogRemote.lineUntilMs = CurrentMs + (std::min)(9000, 1500 + 60 * (int)text.size());
            DialogRemote.choices.clear();
            t["event"] = "dialog_line_received";
            t["ou"] = e.value("ou", std::string(""));
            t["hasText"] = !text.empty();
            t["watching"] = DialogRemote.watching;
            DialogRemote.lineWav = e.value("wav", std::string(""));
            DialogStopLine();   // the talker finished or skipped the last line
            if (DialogRemote.watching) {
                t["played"] = DialogPlayLine();
                t["handle"] = DialogSoundHandle;
            }
        }
        DialogTestLog(t);
    }
}
