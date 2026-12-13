namespace GOTHIC_ENGINE {
    // Keep NPCs alive around every player, not only around the host's hero.
    //
    // The engine's spawn manager inserts NPCs whose routine position is within the insert range
    // of its camera position (the local hero) and removes them beyond the remove range. On the
    // host that means nobody simulates the NPCs around a player who is far away, so that player
    // sees them frozen. With "spawnAroundPlayers": true the host runs the insert check once more
    // for each other player's position, and does not remove an NPC that is near any player.
    // The normal ranges stay small, so the host runs only NPCs near some player.
    //
    // Host only. Config: "spawnAroundPlayers": true (default false while it is being tested).

    static bool SpawnConfigRead = false;
    static bool SpawnAroundPlayers = false;
    static bool SpawnInExtraCheck = false;

    static void SpawnReadConfig() {
        SpawnConfigRead = true;
        SpawnAroundPlayers = CoopConfig.value("spawnAroundPlayers", false);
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
