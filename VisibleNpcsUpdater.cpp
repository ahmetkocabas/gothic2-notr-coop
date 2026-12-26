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

            // A player who comes (back) near an NPC may have dropped it while it was away, and only
            // changes are sent: tell everything about the NPC again (a dead one never changes).
            static std::map<string, std::set<string>> nearPlayer;
            for (auto& pair : SyncNpcs) {
                auto remote = pair.second;
                if (!remote || !IsCoopPlayer(remote->name) || !remote->lastPositionFromServer) {
                    continue;
                }
                std::set<string> now;
                auto& before = nearPlayer[remote->name];
                for (auto& bn : updatedBroadcastNpcs) {
                    if (remote->lastPositionFromServer->Distance(bn.second->npc->GetPositionWorld()) < BROADCAST_DISTANCE) {
                        now.insert(bn.first);
                        if (!before.count(bn.first) && BroadcastNpcs.count(bn.first)) {
                            bn.second->Reinit();
                        }
                    }
                }
                before = now;
            }

            BroadcastNpcs = updatedBroadcastNpcs;
        }
    }
}