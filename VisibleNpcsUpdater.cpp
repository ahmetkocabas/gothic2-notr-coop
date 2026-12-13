namespace GOTHIC_ENGINE {
    void UpdateVisibleNpc() {
        PluginState = "UpdateVisibleNpc";

        if (ServerThread) {
            std::vector<zVEC3> centers = { player->GetPositionWorld() };
            for (auto& pair : SyncNpcs) {
                auto remote = pair.second;
                if (remote && IsCoopPlayer(remote->name) && remote->lastPositionFromServer) {
                    centers.push_back(*remote->lastPositionFromServer);
                }
            }
            auto npcs = GetVisibleNpcs(centers);
            std::map<string, LocalNpc*> updatedBroadcastNpcs;

            for each (auto npc in npcs)
            {
                if (NpcToUniqueNameList.count(npc) == 0) {
                    continue;
                }

                auto npcUniqueName = NpcToUniqueNameList[npc];
                if (BroadcastNpcs.count(npcUniqueName) == 0) {
                    updatedBroadcastNpcs[npcUniqueName] = new LocalNpc(npc, npcUniqueName);
                }
                else {
                    updatedBroadcastNpcs[npcUniqueName] = BroadcastNpcs[npcUniqueName];
                }
            }

            BroadcastNpcs = updatedBroadcastNpcs;
        }
    }
}