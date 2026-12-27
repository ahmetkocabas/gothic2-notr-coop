namespace GOTHIC_ENGINE {
    void StorySyncApply(json& e);      // StorySync.cpp
    void StorySyncOnPlayerJoined();    // StorySync.cpp
    void DialogShareApply(json& e);    // DialogShare.cpp
    void DialogOnPlayerJoined();       // DialogShare.cpp
    void RewardShareApply(json& e);    // RewardShare.cpp
    void WorldShareApply(json& e);     // WorldShare.cpp
    void SaveShareApply(json& e);      // SaveShare.cpp
    void TimeShareApply(json& e);      // TimeShare.cpp
    void LevelShareApply(json& e);     // LevelShare.cpp
    void NpcShareApply(json& e);       // NpcShare.cpp
    void NpcShareSendFullSoon();       // NpcShare.cpp

    void ProcessCoopPacket(json e, ENetEvent packet) {
        auto id = e["id"].get<std::string>();
        auto type = e["type"].get<int>();

        // story changes are not about one NPC and must not be lost while sync is paused
        if (type == SYNC_STORY) {
            StorySyncApply(e);
            return;
        }
        if (type == COOP_SAVE || type == COOP_LOAD || type == STORY_RESYNC) {
            SaveShareApply(e);
            return;
        }
        if (type == LEVEL_CHANGE) {
            LevelShareApply(e);
            return;
        }
        if (type == NPC_STATE || type == NPC_ATTACK || type == NPC_INSERT || type == ROOM_GUILD) {
            NpcShareApply(e);
            return;
        }
        if (type == TIME_SET) {
            TimeShareApply(e);
            return;
        }
        if (type == WORLD_MOB) {
            WorldShareApply(e);
            return;
        }
        if (type == SYNC_REWARD) {
            RewardShareApply(e);
            return;
        }
        if (type == DIALOG_START || type == DIALOG_LINE || type == DIALOG_END || type == DIALOG_CHOICES) {
            DialogShareApply(e);
            return;
        }
        auto npcToSync = SyncNpcs.count(id.c_str()) ? SyncNpcs[id.c_str()] : NULL;

        if (type == SYNC_PLAYER_NAME) {
            auto connectId = e["connectId"].get<enet_uint32>();

            if (connectId == packet.peer->connectID) {
                std::string name = e["name"].get<std::string>();
                MyselfId = name.c_str();
            }

            return;
        }

        if (type == PLAYER_DISCONNECT) {
            string name = e["name"].get<std::string>().c_str();
            ChatLog(string::Combine("%s disconnected.", name));

            removeSyncedNpc(name);
            return;
        }

        if (IsCoopPaused) {
            return;
        }

        if (type == SYNC_SPELL_CAST) {
            //ChatLog(e.dump().c_str());
        }

        if (npcToSync == NULL) {
            if (IsCoopPlayer(id)) {
                npcToSync = addSyncedNpc(id.c_str());
                if (Myself) {
                    Myself->Reinit();
                }
            }
            else if (UniqueNameToNpcList.count(id.c_str())) {
                npcToSync = addSyncedNpc(id.c_str());
            }
        }

        if (npcToSync) {
            npcToSync->localUpdates.push_back(e);
        }
    }

    void ProcessServerPacket(ENetEvent packet) {
        switch (packet.type) {
        case ENET_EVENT_TYPE_CONNECT:
        {
            auto playerName = string::Combine("FRIEND_%i", GetFreePlayerId());
            ChatLog(string::Combine("(Server) We got a new connection %s", string(playerName)));

            json j;
            j["id"] = "HOST";
            j["type"] = SYNC_PLAYER_NAME;
            j["name"] = string(playerName).ToChar();
            j["connectId"] = packet.peer->connectID;
            ReadyToSendJsons.enqueue(j);

            addSyncedNpc(playerName);
            StorySyncOnPlayerJoined();
            NpcShareSendFullSoon();
            DialogOnPlayerJoined();

            auto d = new PeerData();
            d->name = playerName;
            packet.peer->data = d;

            if (Myself) {
                Myself->Reinit();
            }
            for each (auto n in BroadcastNpcs)
            {
                n.second->Reinit();
            }
            break;
        }
        case ENET_EVENT_TYPE_RECEIVE:
        {
            auto player = (PeerData*)packet.peer->data;
            auto dataLenght = packet.packet->dataLength;
            const char* data = (const char*)packet.packet->data;

            std::vector<std::uint8_t> bytesVector;
            for (int i = 0; i < dataLenght; i++) {
                bytesVector.push_back(data[i]);
            }

            auto j = json::from_bson(bytesVector);
            j["id"] = player->name.ToChar();

            ReadyToBeDistributedPackets.enqueue(j);
            ProcessCoopPacket(j, packet);
            SaveNetworkPacket(j.dump(-1, ' ', false, json::error_handler_t::ignore).c_str());
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT:
        {
            auto remoteNpc = (PeerData*)(packet.peer->data);
            ChatLog(string::Combine("%s disconnected.", remoteNpc->name));

            json j;
            j["id"] = "HOST";
            j["type"] = PLAYER_DISCONNECT;
            j["name"] = string(remoteNpc->name).ToChar();
            ReadyToSendJsons.enqueue(j);

            removeSyncedNpc(remoteNpc->name);
            packet.peer->data = NULL;
            break;
        }
        }
    }

    void ProcessClientPacket(ENetEvent packet) {
        switch (packet.type) {
        case ENET_EVENT_TYPE_RECEIVE:
        {
            auto dataLenght = packet.packet->dataLength;
            const char* data = (const char*)packet.packet->data;
            std::vector<std::uint8_t> bytesVector;
            for (int i = 0; i < dataLenght; i++) {
                bytesVector.push_back(data[i]);
            }

            auto j = json::from_bson(bytesVector);
            ProcessCoopPacket(j, packet);
            SaveNetworkPacket(j.dump(-1, ' ', false, json::error_handler_t::ignore).c_str());

            CurrentPing = packet.peer->roundTripTime;
            enet_packet_destroy(packet.packet);
            break;
        }
        case ENET_EVENT_TYPE_DISCONNECT:
        {
            ChatLog("Connection to the server lost.");
            break;
        }
        }
    }

    void PacketProcessorLoop() {
        PluginState = "PacketProcessorLoop";
        if (ReadyToBeReceivedPackets.isEmpty()) {
            return;
        }

        while (!ReadyToBeReceivedPackets.isEmpty()) {
            auto packet = ReadyToBeReceivedPackets.dequeue();

            if (ServerThread) {
                ProcessServerPacket(packet);
            }
            else if (ClientThread)
            {
                ProcessClientPacket(packet);
            }
        }
    }
}