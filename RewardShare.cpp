namespace GOTHIC_ENGINE {
    // Rewards from dialogs and quests: what the talker's hero got while a dialog was open (the
    // dialog scripts give quest rewards with B_GivePlayerXP and CreateInvItems / B_GiveInvItems)
    // is shared with the other players when the dialog ends.
    //
    // Config "rewardMode":
    //   "all"   (default) every other player gets the same XP and the same items
    //   "split" items stay with the talker; the XP is divided by the number of players
    //           (the talker gives back the part it got for the others)
    //   "off"   nothing is shared
    // Dialogs that opened the trade screen do not share items (bought items stay with the buyer).
    // Every player should use the same mode; the talker's mode decides.

    static bool RewardConfigRead = false;
    static std::string RewardMode = "all";

    static bool RewardDialogOpen = false;
    static bool RewardSawTrade = false;
    static long long RewardXpAtStart = 0;
    static std::map<std::string, int> RewardItemsAtStart;

    static void RewardTestLog(json j) {
        if (AutoTestEnabled) {
            AutoTestWrite(j);
        }
    }

    static void RewardReadConfig() {
        RewardConfigRead = true;
        RewardMode = CoopConfig.value("rewardMode", std::string("all"));
    }

    static std::map<std::string, int> RewardReadInventory() {
        std::map<std::string, int> items;
        for (auto node = player->inventory2.inventory.next; node; node = node->next) {
            auto item = node->data;
            if (item) {
                items[std::string(item->GetInstanceName().ToChar())] += item->amount;
            }
        }
        return items;
    }

    static int RewardPlayerCount() {
        return 1 + (int)PlayerNpcs.size();
    }

    static void RewardGiveXp(int xp) {
        if (xp <= 0) {
            return;
        }
        // the game's own function: experience message and level-up included
        int index = parser->GetIndex(zSTRING("B_GIVEPLAYERXP"));
        if (index >= 0) {
            parser->CallFunc(index, xp);
        }
        else {
            player->experience_points += xp;
        }
    }

    void RewardShareLoop() {
        if (!RewardConfigRead) {
            RewardReadConfig();
        }
        if (RewardMode == "off" || (!ServerThread && !ClientThread) || !player || IsLoadingLevel) {
            return;
        }

        auto& infoMan = oCInformationManager::GetInformationManager();
        oCNpc* partner = infoMan.Npc && infoMan.Npc != player ? infoMan.Npc : player->talkOther;
        bool open = !infoMan.HasFinished() && partner && partner != player;

        if (open && !RewardDialogOpen) {
            RewardDialogOpen = true;
            RewardSawTrade = false;
            RewardXpAtStart = (long long)player->experience_points;
            RewardItemsAtStart = RewardReadInventory();
        }
        if (open && infoMan.Mode == oCInformationManager::INFO_MGR_MODE_TRADE) {
            RewardSawTrade = true;
        }
        if (!open && RewardDialogOpen) {
            RewardDialogOpen = false;
            long long xp = (long long)player->experience_points - RewardXpAtStart;
            json items = json::array();
            if (!RewardSawTrade) {
                for (auto& pair : RewardReadInventory()) {
                    auto before = RewardItemsAtStart.find(pair.first);
                    int gained = pair.second - (before == RewardItemsAtStart.end() ? 0 : before->second);
                    if (gained > 0) {
                        items.push_back({ pair.first, gained });
                    }
                }
            }
            int players = RewardPlayerCount();
            if ((xp <= 0 && items.empty()) || players < 2) {
                return;
            }

            if (RewardMode == "split" && xp > 0) {
                // keep our own share only
                long long others = xp - xp / players;
                player->experience_points = (unsigned long)((long long)player->experience_points - others);
            }

            json j;
            j["type"] = SYNC_REWARD;
            j["id"] = std::string(MyselfId.ToChar());
            j["mode"] = RewardMode;
            j["xp"] = xp > 0 ? xp : 0;
            j["players"] = players;
            j["items"] = RewardMode == "split" ? json::array() : items;
            ReadyToSendJsons.enqueue(j);

            json t = j;
            t["event"] = "reward_sent";
            t["trade"] = RewardSawTrade;
            t["xpKept"] = (long long)player->experience_points - RewardXpAtStart;
            RewardTestLog(t);
        }
    }

    // Called on the main thread from ProcessCoopPacket for SYNC_REWARD packets of other players.
    void RewardShareApply(json& e) {
        if (!RewardConfigRead) {
            RewardReadConfig();
        }
        if (!player || !parser) {
            return;
        }
        auto mode = e.value("mode", std::string("all"));
        long long xp = e.value("xp", 0LL);
        int players = (std::max)(1, e.value("players", 1));
        int xpGiven = (int)(mode == "split" ? xp / players : xp);
        RewardGiveXp(xpGiven);

        int itemsGiven = 0;
        for (auto& item : e.value("items", json::array())) {
            auto name = item[0].get<std::string>();
            int count = item[1].get<int>();
            int index = parser->GetIndex(zSTRING(name.c_str()));
            if (index >= 0 && count > 0) {
                player->CreateItems(index, count);
                itemsGiven += count;
            }
        }
        if (xpGiven > 0 || itemsGiven > 0) {
            ChatLog(string::Combine("Reward from %s: %i XP, %i items.", string(e.value("id", std::string("")).c_str()), xpGiven, itemsGiven));
        }

        json t;
        t["event"] = "reward_applied";
        t["from"] = e.value("id", std::string(""));
        t["mode"] = mode;
        t["xp"] = xpGiven;
        t["items"] = itemsGiven;
        RewardTestLog(t);
    }
}
