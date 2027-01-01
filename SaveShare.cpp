namespace GOTHIC_ENGINE {
    // Shared saves: the host decides when everybody saves and loads.
    //
    // When the host saves into a slot, every client saves its own game into the same slot at the
    // same moment (COOP_SAVE): each keeps its own hero, the world is in sync. When the host loads a
    // slot, every client loads the same slot (COOP_LOAD), so loading an older save rewinds
    // everybody; afterwards the host sends its whole story state again. A client that loads a game
    // on its own asks the host for the story state (STORY_RESYNC).
    //
    // Config "sharedSaves" (default true).

    void StorySyncOnPlayerJoined();   // StorySync.cpp: makes the host send its whole story state

    void NpcShareWriteSave(int slot);  // NpcShare.cpp: who the guides and companions belong to
    void NpcShareReadSave(int slot);

    static bool SaveConfigRead = false;
    static bool SaveShared = true;
    static bool SaveRemoteRequest = false;   // the current save/load was asked for by the host

    static void SaveReadConfig() {
        SaveConfigRead = true;
        SaveShared = CoopConfig.value("sharedSaves", true);
    }

    static bool SaveSlotExists(int slot) {
        if (slot <= 0) {
            return true;   // quick save slot: let the game decide
        }
        std::string path = std::string(GothicExeFolderPath) + "\\..\\Saves\\savegame" + std::to_string(slot) + "\\SAVEDAT.SAV";
        std::ifstream f(path);
        return f.good();
    }

#if ENGINE >= Engine_G2
    void __fastcall oCGame_WriteSavegame(oCGame*, void*, int, int);
    CInvoke<void(__thiscall*)(oCGame*, int, int)> Ivk_oCGame_WriteSavegame(0x006C5250, &oCGame_WriteSavegame);
    void __fastcall oCGame_WriteSavegame(oCGame* _this, void* vtable, int slot, int globals) {
        Ivk_oCGame_WriteSavegame(_this, slot, globals);
        NpcShareWriteSave(slot);

        if (!SaveConfigRead) {
            SaveReadConfig();
        }
        // slot -1: the engine keeps the world it is leaving during a level change, not a save
        if (SaveShared && ServerThread && !SaveRemoteRequest && slot >= 0) {
            json j;
            j["type"] = COOP_SAVE;
            j["id"] = "HOST";
            j["slot"] = slot;
            ReadyToSendJsons.enqueue(j);
            ChatLog(string::Combine("Saved in slot %i for everybody.", slot));
            WorldTestLog(json({ { "event", "coop_save_sent" }, { "slot", slot } }));
        }
    }

    void __fastcall oCGame_LoadSavegame(oCGame*, void*, int, int);
    CInvoke<void(__thiscall*)(oCGame*, int, int)> Ivk_oCGame_LoadSavegame(0x006C67D0, &oCGame_LoadSavegame);
    void __fastcall oCGame_LoadSavegame(oCGame* _this, void* vtable, int slot, int globals) {
        if (!SaveConfigRead) {
            SaveReadConfig();
        }
        bool hostLoad = SaveShared && ServerThread && !SaveRemoteRequest;
        if (hostLoad) {
            // the clients load the same slot; their packets wait until our load is done
            json j;
            j["type"] = COOP_LOAD;
            j["id"] = "HOST";
            j["slot"] = slot;
            ReadyToSendJsons.enqueue(j);
            WorldTestLog(json({ { "event", "coop_load_sent" }, { "slot", slot } }));
        }

        NpcShareReadSave(slot);
        Ivk_oCGame_LoadSavegame(_this, slot, globals);

        if (hostLoad) {
            // the story state as it is in this save, to everybody
            StorySyncOnPlayerJoined();
        }
        else if (SaveShared && ClientThread && !SaveRemoteRequest) {
            // we loaded on our own: get the host's story state again
            json j;
            j["type"] = STORY_RESYNC;
            j["id"] = std::string(MyselfId.ToChar());
            ReadyToSendJsons.enqueue(j);
            WorldTestLog(json({ { "event", "story_resync_asked" }, { "slot", slot } }));
        }
    }
#endif

    // Client: what the host asked for and is not done yet, -1 = nothing. A game saved in the middle of
    // a dialog keeps the dialog camera: after loading it the camera stays near the origin of the map
    // and the engine takes everybody out of the world who is 50 m from there. The game itself never
    // saves during a dialog, so we wait for its end; a load does not wait, it ends the dialog.
    static int SavePendingSlot = -1;
    static int SavePendingLoad = -1;
    static long long SaveTalkedMs = 0;
    static long long SaveLoadAskedMs = 0;

    void SaveShareLoop() {
        if ((SavePendingSlot < 0 && SavePendingLoad < 0) || !ClientThread || !ogame || !player || IsLoadingLevel) {
            return;
        }
        // somebody who insists on talking opens the dialog again and again: at most 10 s for a load
        bool late = SavePendingLoad >= 0 && CurrentMs - SaveLoadAskedMs > 10000;
        if (IsPlayerTalkingWithAnybody() && !late) {
            SaveTalkedMs = CurrentMs;
            auto& infoMan = oCInformationManager::GetInformationManager();
            if (SavePendingLoad >= 0 && !infoMan.HasFinished()) {
                infoMan.Exit();
            }
            return;
        }
        // the scripts tidy up after a dialog
        if (!late && CurrentMs - SaveTalkedMs < (SavePendingLoad >= 0 ? 300 : 1500)) {
            return;
        }
        if (SavePendingSlot >= 0) {
            int slot = SavePendingSlot;
            SavePendingSlot = -1;
            player->aiscriptvars[GetAivIndex("AIV_INVINCIBLE", 4)] = FALSE;    // the mark of a hero who talks
            SaveRemoteRequest = true;
            ogame->WriteSavegame(slot, TRUE);
            SaveRemoteRequest = false;
            ChatLog(string::Combine("The host saved: saved in slot %i too.", slot));
            WorldTestLog(json({ { "event", "coop_save_done" }, { "slot", slot } }));
        }
        if (SavePendingLoad >= 0) {
            int slot = SavePendingLoad;
            SavePendingLoad = -1;
            if (!SaveSlotExists(slot)) {
                ChatLog(string::Combine("The host loaded slot %i, but there is no save in that slot here.", slot));
                WorldTestLog(json({ { "event", "coop_load_missing" }, { "slot", slot } }));
                return;
            }
            WorldTestLog(json({ { "event", "coop_load_start" }, { "slot", slot } }));
            SaveRemoteRequest = true;
            ogame->LoadSavegame(slot, TRUE);
            SaveRemoteRequest = false;
            WorldTestLog(json({ { "event", "coop_load_done" }, { "slot", slot }, { "me", json::array({ (int)player->GetPositionWorld()[0], (int)player->GetPositionWorld()[1], (int)player->GetPositionWorld()[2] }) } }));
        }
    }

    // Called on the main thread from ProcessCoopPacket for COOP_SAVE, COOP_LOAD and STORY_RESYNC.
    void SaveShareApply(json& e) {
        if (!SaveConfigRead) {
            SaveReadConfig();
        }
        auto type = e["type"].get<int>();
        if (type == STORY_RESYNC) {
            if (ServerThread) {
                StorySyncOnPlayerJoined();
                WorldTestLog(json({ { "event", "story_resync_sent" }, { "for", e.value("id", std::string("")) } }));
            }
            return;
        }
        if (!SaveShared || !ClientThread || !ogame) {
            return;
        }
        int slot = e.value("slot", -1);
        if (type == COOP_SAVE) {
            SavePendingSlot = slot;
            if (IsPlayerTalkingWithAnybody()) {
                ChatLog(string::Combine("The host saved: slot %i is saved here after your dialog.", slot));
                WorldTestLog(json({ { "event", "coop_save_waits" }, { "slot", slot } }));
            }
        }
        else if (type == COOP_LOAD) {
            SavePendingLoad = slot;
            SaveLoadAskedMs = GetCurrentMs();
        }
        SaveShareLoop();
    }
}
