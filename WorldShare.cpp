namespace GOTHIC_ENGINE {
    // Chests and doors: what one player changes reaches the others.
    //
    // Chests (oCMobContainer) and doors (oCMobDoor) are static world objects, so every copy has
    // them at the same place; they are identified by kind and rounded position. Every second each
    // copy compares the chests and doors within 15 m of its hero with what it last knew (door
    // open/closed, locked, chest contents) and sends the changes (WORLD_MOB). The receiver applies
    // them wherever the object is and takes them into its own baseline, so nothing echoes.
    //
    // Config "worldSync" (default true).

    static bool WorldConfigRead = false;
    static bool WorldSyncOn = true;
    static bool WorldIndexed = false;
    static long long WorldLastCheckMs = 0;

    struct WorldMobState {
        int state = 0;
        int locked = 0;
        std::map<std::string, int> items;
        bool operator==(const WorldMobState& o) const { return state == o.state && locked == o.locked && items == o.items; }
    };
    static std::map<std::string, oCMobInter*> WorldMobs;
    static std::map<std::string, WorldMobState> WorldBaseline;

    static void WorldReadConfig() {
        WorldConfigRead = true;
        WorldSyncOn = CoopConfig.value("worldSync", true);
    }

    static std::string WorldMobId(const char* kind, zCVob* vob) {
        auto p = vob->GetPositionWorld();
        char buf[96];
        sprintf_s(buf, "%s:%d:%d:%d", kind, (int)floor(p[0] / 20.f + 0.5f), (int)floor(p[1] / 20.f + 0.5f), (int)floor(p[2] / 20.f + 0.5f));
        return buf;
    }

    static void WorldIndex() {
        WorldMobs.clear();
        WorldBaseline.clear();
        auto world = ogame->GetGameWorld();
        zCArray<zCVob*> found;
        world->SearchVobListByClass(oCMobContainer::classDef, found, &world->globalVobTree);
        for (int i = 0; i < found.GetNum(); i++) {
            WorldMobs[WorldMobId("chest", found[i])] = (oCMobInter*)found[i];
        }
        zCArray<zCVob*> doors;
        world->SearchVobListByClass(oCMobDoor::classDef, doors, &world->globalVobTree);
        for (int i = 0; i < doors.GetNum(); i++) {
            WorldMobs[WorldMobId("door", doors[i])] = (oCMobInter*)doors[i];
        }
        WorldIndexed = true;
        WorldTestLog(json({ { "event", "world_indexed" }, { "chests", found.GetNum() }, { "doors", doors.GetNum() } }));
    }

    static bool WorldIsChest(const std::string& id) {
        return id.compare(0, 6, "chest:") == 0;
    }

    static WorldMobState WorldRead(const std::string& id, oCMobInter* mob) {
        WorldMobState s;
        s.state = mob->state;
        s.locked = ((oCMobLockable*)mob)->locked ? 1 : 0;
        if (WorldIsChest(id)) {
            auto chest = (oCMobContainer*)mob;
            for (auto node = chest->containList.next; node; node = node->next) {
                if (node->data) {
                    s.items[std::string(node->data->GetInstanceName().ToChar())] += node->data->amount;
                }
            }
        }
        return s;
    }

    // Load handling: the world was replaced, objects are new.
    void WorldShareReset() {
        WorldIndexed = false;
        WorldMobs.clear();
        WorldBaseline.clear();
    }

    void WorldShareLoop() {
        if (!WorldConfigRead) {
            WorldReadConfig();
        }
        if (!WorldSyncOn || (!ServerThread && !ClientThread) || IsCoopPaused || IsLoadingLevel || !player) {
            return;
        }
        if (!WorldIndexed) {
            WorldIndex();
        }
        if (CurrentMs - WorldLastCheckMs < 1000) {
            return;
        }
        WorldLastCheckMs = CurrentMs;

        auto me = player->GetPositionWorld();
        for (auto& pair : WorldMobs) {
            auto mob = pair.second;
            if (!mob || (mob->GetPositionWorld() - me).LengthApprox() > 1500) {
                continue;
            }
            auto now = WorldRead(pair.first, mob);
            auto base = WorldBaseline.find(pair.first);
            if (base == WorldBaseline.end()) {
                WorldBaseline[pair.first] = now;   // first look: nothing to report
                continue;
            }
            if (base->second == now) {
                continue;
            }
            base->second = now;

            json j;
            j["type"] = WORLD_MOB;
            j["id"] = std::string(MyselfId.ToChar());
            j["mob"] = pair.first;
            j["state"] = now.state;
            j["locked"] = now.locked;
            if (WorldIsChest(pair.first)) {
                json items = json::array();
                for (auto& it : now.items) {
                    items.push_back({ it.first, it.second });
                }
                j["items"] = items;
            }
            ReadyToSendJsons.enqueue(j);

            json t = j;
            t["event"] = "world_mob_sent";
            WorldTestLog(t);
        }
    }

    static void WorldSetChestItems(oCMobContainer* chest, const std::map<std::string, int>& want) {
        // remove what is too much
        bool changed = true;
        while (changed) {
            changed = false;
            std::map<std::string, int> have;
            for (auto node = chest->containList.next; node; node = node->next) {
                if (node->data) {
                    have[std::string(node->data->GetInstanceName().ToChar())] += node->data->amount;
                }
            }
            for (auto node = chest->containList.next; node; node = node->next) {
                auto item = node->data;
                if (!item) {
                    continue;
                }
                std::string name = item->GetInstanceName().ToChar();
                auto w = want.find(name);
                int target = w == want.end() ? 0 : w->second;
                int extra = have[name] - target;
                if (extra > 0) {
                    auto removed = chest->Remove(item, (std::min)(extra, item->amount));
                    if (removed && removed != item) {
                        removed->Release();
                    }
                    changed = true;
                    break;   // the list changed: start over
                }
            }
        }
        // add what is missing
        std::map<std::string, int> have;
        for (auto node = chest->containList.next; node; node = node->next) {
            if (node->data) {
                have[std::string(node->data->GetInstanceName().ToChar())] += node->data->amount;
            }
        }
        for (auto& w : want) {
            int missing = w.second - have[w.first];
            if (missing <= 0) {
                continue;
            }
            int index = parser->GetIndex(zSTRING(w.first.c_str()));
            if (index < 0) {
                continue;
            }
            auto item = CreateCoopItem(index);
            if (item) {
                item->amount = missing;
                chest->Insert(item);
            }
        }
    }

    // Called on the main thread from ProcessCoopPacket for WORLD_MOB packets of other players.
    void WorldShareApply(json& e) {
        if (!WorldConfigRead) {
            WorldReadConfig();
        }
        if (!WorldSyncOn || !ogame || !player) {
            return;
        }
        if (!WorldIndexed) {
            WorldIndex();
        }
        auto id = e.value("mob", std::string(""));
        auto found = WorldMobs.find(id);
        json t;
        t["event"] = "world_mob_applied";
        t["mob"] = id;
        t["found"] = found != WorldMobs.end();
        if (found == WorldMobs.end() || !found->second) {
            WorldTestLog(t);
            return;
        }
        auto mob = found->second;
        int state = e.value("state", mob->state);
        if (mob->state != state) {
            // the object's own state change: plays its animation (door swings open or closed)
            mob->SendStateChange(mob->state, state);
            mob->state = state;
        }
        ((oCMobLockable*)mob)->locked = e.value("locked", 0) ? 1 : 0;
        if (WorldIsChest(id) && e.contains("items")) {
            std::map<std::string, int> want;
            for (auto& it : e["items"]) {
                want[it[0].get<std::string>()] = it[1].get<int>();
            }
            WorldSetChestItems((oCMobContainer*)mob, want);
        }
        auto now = WorldRead(id, mob);
        WorldBaseline[id] = now;
        t["state"] = now.state;
        t["locked"] = now.locked;
        t["itemKinds"] = (int)now.items.size();
        WorldTestLog(t);
    }

    // test hooks (autotest pokes): change the nearest chest or door the way a player would
    json WorldPokeForTest(const std::string& what) {
        if (!WorldIndexed) {
            WorldIndex();
        }
        json r;
        auto me = player->GetPositionWorld();
        std::string bestId;
        float best = 1e9f;
        for (auto& pair : WorldMobs) {
            bool chest = WorldIsChest(pair.first);
            if (!pair.second || (what == "chestTake" && !chest) || (what == "doorToggle" && chest)) {
                continue;
            }
            if (what == "unlock" && !((oCMobLockable*)pair.second)->locked) {
                continue;   // only something that is locked can be unlocked
            }
            if (what == "chestTake" && ((oCMobContainer*)pair.second)->containList.next == NULL) {
                continue;   // an empty chest tells nothing
            }
            float d = (pair.second->GetPositionWorld() - me).LengthApprox();
            if (d < best) {
                best = d;
                bestId = pair.first;
            }
        }
        r["mob"] = bestId;
        r["dist"] = (int)best;
        if (bestId.empty() || best > 1500) {
            r["done"] = false;
            return r;
        }
        auto mob = WorldMobs[bestId];
        if (what == "chestTake") {
            auto chest = (oCMobContainer*)mob;
            auto item = chest->containList.next ? chest->containList.next->data : NULL;
            if (item) {
                r["took"] = std::string(item->GetInstanceName().ToChar());
                auto removed = chest->Remove(item, item->amount);
                if (removed) {
                    player->PutInInv(removed);
                }
            }
        }
        else if (what == "doorToggle") {
            int to = mob->state == 0 ? 1 : 0;
            mob->SendStateChange(mob->state, to);
            mob->state = to;
            r["state"] = to;
        }
        else if (what == "unlock") {
            ((oCMobLockable*)mob)->locked = 0;
        }
        r["done"] = true;
        return r;
    }
}
