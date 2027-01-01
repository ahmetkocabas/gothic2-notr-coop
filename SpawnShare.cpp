namespace GOTHIC_ENGINE {
    // Keep NPCs alive around every player, not only around the host's hero.
    //
    // The engine's spawn manager inserts NPCs whose routine position is within the insert range
    // of its camera position (the local hero) and removes them beyond the remove range. On the
    // host that means nobody simulates the NPCs around a player who is far away, so that player
    // sees them frozen. With "spawnAroundPlayers" (default true) the host runs the insert check once more
    // for each other player's position, and does not remove an NPC that is near any player.
    // The normal ranges stay small, so the host runs only NPCs near some player.
    //
    // Host only. Config: "spawnAroundPlayers" (default true; the same value for every
    // player: a client uses it to know whether the host covers the area around it).

    bool NpcShareKeepsInWorld(oCNpc* npc);   // NpcShare.cpp

    static bool SpawnConfigRead = false;
    static bool SpawnAroundPlayers = true;
    static bool SpawnInExtraCheck = false;

    static void SpawnReadConfig() {
        SpawnConfigRead = true;
        SpawnAroundPlayers = CoopConfig.value("spawnAroundPlayers", true);
    }

    // Does this copy run the NPCs around every player? (the host with "spawnAroundPlayers")
    bool SpawnCoversPlayers() {
        if (!SpawnConfigRead) {
            SpawnReadConfig();
        }
        return ServerThread && SpawnAroundPlayers;
    }

    // The engine's InsertNpc does nothing, and says nothing, when the place is farther than the insert
    // range from the camera. A player who joined or loaded far from the host had no body there:
    // monsters, guides and companions did not see that player.
    void SpawnInsertAnywhere(oCNpc* npc, const zVEC3& pos) {
        auto spawn = ogame->spawnman;
        zVEC3 cam = spawn->camPos;
        spawn->camPos = pos;
        spawn->InsertNpc(npc, pos);
        spawn->camPos = cam;
    }

    static std::vector<zVEC3> SpawnRemotePlayerPositions() {
        std::vector<zVEC3> out;
        for (auto& pair : SyncNpcs) {
            auto remote = pair.second;
            if (remote && IsCoopPlayer(remote->name) && remote->lastPositionFromServer) {
                out.push_back(*remote->lastPositionFromServer);
            }
        }
        return out;
    }

    void WorldTestLog(json j) {
        if (AutoTestEnabled) {
            AutoTestWrite(j);
        }
    }

    // Client: NPCs of a group (several of the same kind, e.g. goblins at one spawn point) that the
    // host does not drive although the host covers this area are extra copies the host does not
    // have (the client got there first and spawned its own). They stay alive here while the
    // host's ones die, so they are removed after a few seconds. Named NPCs are never touched.
    // Config "removeOrphanNpcs" (default true).
    static std::map<oCNpc*, long long> OrphanSince;
    static long long OrphanLastCheckMs = 0;

    void OrphanCleanupLoop() {
        if (!ClientThread || IsCoopPaused || !player || IsLoadingLevel || !CoopConfig.value("removeOrphanNpcs", true)) {
            return;
        }
        if (CurrentMs - OrphanLastCheckMs < 1000) {
            return;
        }
        OrphanLastCheckMs = CurrentMs;

        // does the host cover the area around us? (it is near, or it spawns around every player)
        bool covered = CoopConfig.value("spawnAroundPlayers", true);
        auto me = player->GetPositionWorld();
        for (auto& pn : PlayerNpcs) {
            if (pn.second == "HOST" && pn.first && (pn.first->GetPositionWorld() - me).LengthApprox() < BROADCAST_DISTANCE * 0.8f) {
                covered = true;
            }
        }
        if (!covered) {
            OrphanSince.clear();
            return;
        }

        std::map<oCNpc*, long long> still;
        for (auto node = ogame->GetGameWorld()->voblist_npcs->next; node; node = node->next) {
            auto npc = node->data;
            if (!npc || npc == player || npc->IsDead() || PlayerNpcs.count(npc) || npc->vobLeafList.GetNum() == 0) {
                continue;
            }
            if ((npc->GetPositionWorld() - me).LengthApprox() > BROADCAST_DISTANCE * 0.6f) {
                continue;
            }
            if (NamesCounter[string(npc->GetObjectName())] < 2 || !NpcToUniqueNameList.count(npc)) {
                continue;   // named NPC, or not known yet
            }
            if (SyncNpcs.count(NpcToUniqueNameList[npc])) {
                continue;   // driven by the host
            }
            long long since = OrphanSince.count(npc) ? OrphanSince[npc] : CurrentMs;
            if (CurrentMs - since > 6000) {
                WorldTestLog(json({ { "event", "orphan_removed" }, { "npc", std::string(NpcToUniqueNameList[npc].ToChar()) } }));
                ogame->spawnman->DeleteNpc(npc);
                continue;
            }
            still[npc] = since;
        }
        OrphanSince = still;
    }

#if ENGINE >= Engine_G2
    void __fastcall oCSpawnManager_CheckInsertNpc(oCSpawnManager*, void*);
    CInvoke<void(__thiscall*)(oCSpawnManager*)> Ivk_oCSpawnManager_CheckInsertNpc(0x007780B0, &oCSpawnManager_CheckInsertNpc);
    void __fastcall oCSpawnManager_CheckInsertNpc(oCSpawnManager* _this, void* vtable) {
        Ivk_oCSpawnManager_CheckInsertNpc(_this);

        if (!SpawnConfigRead) {
            SpawnReadConfig();
        }
        if (!SpawnAroundPlayers || !ServerThread || SpawnInExtraCheck) {
            return;
        }

        // run the same check as if the camera stood at each other player
        SpawnInExtraCheck = true;
        zVEC3 ownCam = _this->camPos;
        for (auto& pos : SpawnRemotePlayerPositions()) {
            _this->camPos = pos;
            Ivk_oCSpawnManager_CheckInsertNpc(_this);
        }
        _this->camPos = ownCam;
        SpawnInExtraCheck = false;
    }

    int __fastcall oCSpawnManager_CheckRemoveNpc(oCSpawnManager*, void*, oCNpc*);
    CInvoke<int(__thiscall*)(oCSpawnManager*, oCNpc*)> Ivk_oCSpawnManager_CheckRemoveNpc(0x007792E0, &oCSpawnManager_CheckRemoveNpc);
    int __fastcall oCSpawnManager_CheckRemoveNpc(oCSpawnManager* _this, void* vtable, oCNpc* npc) {
        if (!SpawnConfigRead) {
            SpawnReadConfig();
        }
        if (NpcShareKeepsInWorld(npc)) {
            return FALSE;
        }
        if (SpawnAroundPlayers && ServerThread && npc) {
            float range = oCSpawnManager::GetRemoveRange();
            auto p = npc->GetPositionWorld();
            for (auto& pos : SpawnRemotePlayerPositions()) {
                if ((p - pos).LengthApprox() < range) {
                    return FALSE;   // near another player: keep it in the world
                }
            }
        }
        return Ivk_oCSpawnManager_CheckRemoveNpc(_this, npc);
    }
#endif
}
