namespace GOTHIC_ENGINE {
    // Shared story, step 1: what one player's game changes in the story state reaches the others.
    //
    // Every second each copy compares its story state with the last state it knows the others
    // have: script globals (non-const ints), told dialog infos, and the quest log. Changes are
    // sent as one SYNC_STORY packet; the receiver writes them directly (no script runs) and
    // takes them into its own baseline, so they are not sent back. The server relays a client's
    // packet to the other clients like any other packet.
    //
    // Not shared here: items, gold, experience, learned skills, NPC routines. Player-local
    // globals are skipped by name (see StoryIgnored and "storySyncIgnore" in the config).
    //
    // Config: "storySync": true turns it on. "storySyncIgnore": ["NAME", "PREFIX*"] adds names.

    static bool StorySyncEnabled = false;
    static bool StorySyncConfigRead = false;
    static bool StorySyncHaveBaseline = false;
    static long long StorySyncLastMs = 0;
    static bool StorySyncFullPending = false;   // host: a player joined, send everything
    static int StorySyncSeq = 0;

    struct StoryInt { zCPar_Symbol* sym; unsigned int index; std::string name; };
    static std::vector<StoryInt> StoryInts;
    static std::map<std::string, size_t> StoryIntByName;
    static std::vector<int> StoryIntBase;

    static std::map<std::string, oCInfo*> StoryInfoByName;
    static std::set<std::string> StoryToldBase;

    struct StoryTopic { int section; int status; std::vector<std::string> entries; };
    static std::map<std::string, StoryTopic> StoryLogBase;

    static std::vector<std::string> StoryIgnoreExact = {
        "ZSTALKBUGFIX",               // AI state bookkeeping
        "CURRENTLEVEL",               // the world this copy is in
        "BELIARWEAPNEXTLVL", "BELIARNEXTDAMAGECHANCE", "BELIARWEAPCURRENTLVL", // the hero's Claw of Beliar
    };
    static std::vector<std::string> StoryIgnorePrefix = {
        "PLAYER_TALENT",              // learned skills of this hero
        "PLAYER_MOBSI",               // what this hero is doing at a workbench or shrine
        // "this world already got its monsters for chapter n": every copy populates its own world,
        // so taking over another copy's flag would leave this one without them
        "ENTERNW_KAPITEL", "ENTEROW_KAPITEL", "ENTERADW_KAPITEL", "ENTERDI_KAPITEL",
    };

    static bool StoryIgnored(const std::string& name) {
        for (auto& n : StoryIgnoreExact) {
            if (name == n) {
                return true;
            }
        }
        for (auto& p : StoryIgnorePrefix) {
            if (name.compare(0, p.size(), p) == 0) {
                return true;
            }
        }
        return false;
    }

    static void StorySyncReadConfig() {
        StorySyncConfigRead = true;
        StorySyncEnabled = CoopConfig.value("storySync", false);
        if (CoopConfig.contains("storySyncIgnore")) {
            for (auto& v : CoopConfig["storySyncIgnore"]) {
                std::string s = v.get<std::string>();
                std::transform(s.begin(), s.end(), s.begin(), ::toupper);
                if (!s.empty() && s.back() == '*') {
                    StoryIgnorePrefix.push_back(s.substr(0, s.size() - 1));
                }
                else {
                    StoryIgnoreExact.push_back(s);
                }
            }
        }
    }

    static void StoryCollect() {
        StoryInts.clear();
        StoryIntByName.clear();
        auto& table = parser->symtab.table;
        for (int i = 0; i < table.GetNum(); i++) {
            auto sym = table[i];
            if (!sym || sym->type != zPAR_TYPE_INT || (sym->flags & (zPAR_FLAG_CONST | zPAR_FLAG_CLASSVAR | zPAR_FLAG_EXTERNAL))) {
                continue;
            }
            std::string name = sym->name.ToChar();
            if (name.find('.') != std::string::npos || StoryIgnored(name)) {
                continue;
            }
            unsigned int n = sym->ele ? sym->ele : 1;
            for (unsigned int e = 0; e < n; e++) {
                std::string full = n > 1 ? name + "[" + std::to_string(e) + "]" : name;
                StoryIntByName[full] = StoryInts.size();
                StoryInts.push_back({ sym, e, full });
            }
        }

        StoryInfoByName.clear();
        auto im = ogame->GetInfoManager();
        for (auto node = im ? im->infoList.next : NULL; node; node = node->next) {
            if (node->data) {
                StoryInfoByName[node->data->name.ToChar()] = node->data;
            }
        }
    }

    static int StoryReadInt(const StoryInt& v) {
        unsigned int n = v.sym->ele ? v.sym->ele : 1;
        if (n > 1) {
            return v.sym->intdata ? v.sym->intdata[v.index] : 0;
        }
        return v.sym->single_intdata;
    }

    static void StoryWriteInt(const StoryInt& v, int value) {
        unsigned int n = v.sym->ele ? v.sym->ele : 1;
        if (n > 1) {
            if (v.sym->intdata) {
                v.sym->intdata[v.index] = value;
            }
        }
        else {
            v.sym->single_intdata = value;
        }
    }

    static std::set<std::string> StoryReadTold() {
        std::set<std::string> told;
        for (auto& pair : StoryInfoByName) {
            if (pair.second->told) {
                told.insert(pair.first);
            }
        }
        return told;
    }

    static std::map<std::string, StoryTopic> StoryReadLog() {
        std::map<std::string, StoryTopic> log;
        auto& lm = oCLogManager::GetLogManager();
        for (auto node = lm.m_lstTopics.next; node; node = node->next) {
            auto topic = node->data;
            if (!topic) {
                continue;
            }
            StoryTopic t;
            t.section = (int)topic->m_enuSection;
            t.status = (int)topic->m_enuStatus;
            for (auto e = topic->m_lstEntries.next; e; e = e->next) {
                if (e->data) {
                    t.entries.push_back(e->data->m_strDescription.ToChar());
                }
            }
            log[topic->m_strDescription.ToChar()] = t;
        }
        return log;
    }

    static oCLogTopic* StoryFindTopic(const std::string& name) {
        auto& lm = oCLogManager::GetLogManager();
        for (auto node = lm.m_lstTopics.next; node; node = node->next) {
            if (node->data && name == node->data->m_strDescription.ToChar()) {
                return node->data;
            }
        }
        return NULL;
    }

    // Take the current state as what everybody has (session start, after loading a game).
    void StorySyncBaseline() {
        if (!StorySyncConfigRead) {
            StorySyncReadConfig();
        }
        if (!StorySyncEnabled || !parser || !ogame) {
            return;
        }
        StoryCollect();
        StoryIntBase.clear();
        for (auto& v : StoryInts) {
            StoryIntBase.push_back(StoryReadInt(v));
        }
        StoryToldBase = StoryReadTold();
        StoryLogBase = StoryReadLog();
        StorySyncHaveBaseline = true;
    }

    static void StorySyncTestLog(json j);

    // Host: a player joined. It missed every change made before, so it gets the whole state.
    void StorySyncOnPlayerJoined() {
        StorySyncFullPending = true;
    }

    static void StorySyncSendFull() {
        json ints = json::object();
        for (size_t i = 0; i < StoryInts.size(); i++) {
            ints[StoryInts[i].name] = StoryReadInt(StoryInts[i]);
        }
        json told = json::array();
        for (auto& name : StoryReadTold()) {
            told.push_back(name);
        }
        json topics = json::array();
        for (auto& pair : StoryReadLog()) {
            json t;
            t["name"] = pair.first;
            t["section"] = pair.second.section;
            t["status"] = pair.second.status;
            t["entries"] = pair.second.entries;
            topics.push_back(t);
        }
        json j;
        j["type"] = SYNC_STORY;
        j["id"] = std::string(MyselfId.ToChar());
        j["seq"] = ++StorySyncSeq;
        j["full"] = true;
        j["ints"] = ints;
        j["told"] = told;
        j["topics"] = topics;
        ReadyToSendJsons.enqueue(j);

        json t;
        t["event"] = "story_sent_full";
        t["seq"] = StorySyncSeq;
        t["ints"] = (int)ints.size();
        t["told"] = (int)told.size();
        t["topics"] = (int)topics.size();
        StorySyncTestLog(t);
    }

    // Another player's dialog started a new chapter. The script function that starts it shows the
    // chapter screen and adds the chapter's monsters to the current world; copying the chapter
    // number alone would skip both, so this copy runs the function too.
    static int StoryChapterPending = 0;

    static void StoryRunPendingChapter() {
        if (!StoryChapterPending || IsPlayerTalkingWithAnybody()) {
            return;
        }
        int chapter = StoryChapterPending;
        StoryChapterPending = 0;
        auto now = parser->GetSymbol("KAPITEL");
        auto level = parser->GetSymbol("CURRENTLEVEL");
        int func = parser->GetIndex("B_KAPITELWECHSEL");
        if (!now || !level || func < 0 || now->single_intdata >= chapter) {
            return;
        }
        parser->SetInstance("SELF", player);
        parser->SetInstance("OTHER", player);
        parser->SetInstance("HERO", player);
        parser->CallFunc(func, chapter, level->single_intdata);
        // the other copy ran the same function: nothing of this is news to it
        for (size_t i = 0; i < StoryInts.size(); i++) {
            StoryIntBase[i] = StoryReadInt(StoryInts[i]);
        }
        StorySyncTestLog(json({ { "event", "chapter_started_here" }, { "chapter", chapter }, { "level", level->single_intdata } }));
    }

    static void StorySyncStep();

    void StorySyncLoop() {
        StorySyncStep();
        if (StorySyncHaveBaseline && StoryChapterPending && !IsLoadingLevel && player) {
            StoryRunPendingChapter();
        }
    }

    // send now what the next step would send
    void StorySyncFlush() {
        StorySyncLastMs = 0;
        StorySyncStep();
    }

    static void StorySyncStep() {
        if (!StorySyncConfigRead) {
            StorySyncReadConfig();
        }
        if (!StorySyncEnabled || (!ServerThread && !ClientThread) || IsCoopPaused || IsLoadingLevel || !player) {
            return;
        }
        if (!StorySyncHaveBaseline) {
            StorySyncBaseline();
            return;
        }
        if (CurrentMs - StorySyncLastMs < 1000) {
            return;
        }
        StorySyncLastMs = CurrentMs;

        if (StorySyncFullPending && ServerThread) {
            // after the joiner's connection is set up (this runs a second after the join)
            StorySyncFullPending = false;
            StorySyncSendFull();
        }

        json ints = json::object();
        for (size_t i = 0; i < StoryInts.size(); i++) {
            int now = StoryReadInt(StoryInts[i]);
            if (now != StoryIntBase[i]) {
                ints[StoryInts[i].name] = now;
                StoryIntBase[i] = now;
            }
        }

        json told = json::array();
        auto toldNow = StoryReadTold();
        for (auto& name : toldNow) {
            if (!StoryToldBase.count(name)) {
                told.push_back(name);
            }
        }
        StoryToldBase = toldNow;

        json topics = json::array();
        auto logNow = StoryReadLog();
        for (auto& pair : logNow) {
            auto base = StoryLogBase.find(pair.first);
            size_t known = base == StoryLogBase.end() ? 0 : base->second.entries.size();
            bool statusChanged = base == StoryLogBase.end() || base->second.status != pair.second.status;
            if (statusChanged || pair.second.entries.size() > known) {
                json t;
                t["name"] = pair.first;
                t["section"] = pair.second.section;
                t["status"] = pair.second.status;
                json entries = json::array();
                for (size_t e = known; e < pair.second.entries.size(); e++) {
                    entries.push_back(pair.second.entries[e]);
                }
                t["entries"] = entries;
                topics.push_back(t);
            }
        }
        StoryLogBase = logNow;

        if (ints.empty() && told.empty() && topics.empty()) {
            return;
        }

        json j;
        j["type"] = SYNC_STORY;
        j["id"] = std::string(MyselfId.ToChar());
        j["seq"] = ++StorySyncSeq;
        j["ints"] = ints;
        j["told"] = told;
        j["topics"] = topics;
        ReadyToSendJsons.enqueue(j);

        json t;
        t["event"] = "story_sent";
        t["seq"] = StorySyncSeq;
        t["ints"] = ints;
        t["told"] = told;
        t["topics"] = topics.size();
        StorySyncTestLog(t);
    }

    // Called on the main thread from ProcessCoopPacket for SYNC_STORY packets of other players.
    void StorySyncApply(json& e) {
        if (!StorySyncConfigRead) {
            StorySyncReadConfig();
        }
        if (!StorySyncEnabled || !parser || !ogame) {
            return;
        }
        if (!StorySyncHaveBaseline) {
            StorySyncBaseline();
        }

        int intsApplied = 0, toldApplied = 0, entriesApplied = 0;
        json unknown = json::array();

        if (e.contains("ints")) {
            for (auto& item : e["ints"].items()) {
                auto found = StoryIntByName.find(item.key());
                if (found == StoryIntByName.end()) {
                    unknown.push_back(item.key());
                    continue;
                }
                int value = item.value().get<int>();
                if (item.key() == "KAPITEL" && !e.value("full", false) && value > StoryReadInt(StoryInts[found->second])) {
                    StoryChapterPending = value;
                    continue;
                }
                StoryWriteInt(StoryInts[found->second], value);
                StoryIntBase[found->second] = value;
                intsApplied++;
            }
        }

        if (e.contains("told")) {
            for (auto& item : e["told"]) {
                auto name = item.get<std::string>();
                auto found = StoryInfoByName.find(name);
                if (found == StoryInfoByName.end()) {
                    unknown.push_back(name);
                    continue;
                }
                found->second->told = TRUE;
                StoryToldBase.insert(name);
                toldApplied++;
            }
        }

        if (e.contains("topics")) {
            auto& lm = oCLogManager::GetLogManager();
            for (auto& t : e["topics"]) {
                auto name = t["name"].get<std::string>();
                auto topic = StoryFindTopic(name);
                if (!topic) {
                    // what Log_CreateTopic does: a new topic at the head of the list
                    topic = new oCLogTopic();
                    topic->m_strDescription = name.c_str();
                    topic->m_enuSection = (oCLogTopic::zELogSection)t["section"].get<int>();
                    topic->m_enuStatus = oCLogTopic::zELogTopicStatus_Running;
                    lm.m_lstTopics.Insert(topic);
                }
                topic->m_enuStatus = (oCLogTopic::zELogTopicStatus)t["status"].get<int>();
                for (auto& entry : t["entries"]) {
                    auto text = entry.get<std::string>();
                    bool have = false;
                    for (auto n = topic->m_lstEntries.next; n; n = n->next) {
                        if (n->data && text == n->data->m_strDescription.ToChar()) {
                            have = true;
                            break;
                        }
                    }
                    if (!have) {
                        topic->AddEntry(zSTRING(text.c_str()));
                        entriesApplied++;
                    }
                }
            }
            StoryLogBase = StoryReadLog();
        }

        json t;
        t["event"] = "story_applied";
        t["from"] = e.value("id", std::string(""));
        t["seq"] = e.value("seq", 0);
        t["ints"] = intsApplied;
        t["told"] = toldApplied;
        t["entries"] = entriesApplied;
        t["unknown"] = unknown;
        t["full"] = e.value("full", false);
        StorySyncTestLog(t);
    }

    static void StorySyncTestLog(json j) {
        if (AutoTestEnabled) {
            AutoTestWrite(j);
        }
    }
}
