namespace GOTHIC_ENGINE {
    // Developer menu for testing: F7 opens a list of places; 1-9 teleports there, 0 refills
    // hit points and mana, S / K go to the nearest chest / door. Off unless "devMenu": true. Other players see the teleport through
    // the normal position sync. Places can be replaced with
    //   "devLocations": [["City market", "NW_CITY_MERCHANT_TEMPLE_PLACE_01"], ...]  (waypoint names)
    // "devMenuKey" changes the key. Note: the number keys also reach the game (weapon slots).

    static bool DevConfigRead = false;
    static bool DevEnabled = false;
    static bool DevOpen = false;
    static int DevKey = KEY_F7;
    static std::vector<std::pair<std::string, std::string>> DevLocations = {
        { "Xardas' tower",        "NW_XARDAS_START" },
        { "City gate",            "NW_CITY_ENTRANCE_01" },
        { "City market",          "NW_CITY_MERCHANT_TEMPLE_PLACE_01" },
        { "Harbour",              "NW_CITY_HABOUR_02" },
        { "Upper quarter",        "NW_CITY_UPTOWNPARADE_01" },
        { "Tavern (Dead Harpy)",  "NW_TAVERNE_01" },
        { "Onar's farm",          "NW_BIGFARM_ALLEE_01" },
        { "Monastery bridge",     "NW_MONASTERY_BRIDGE_01" },
        { "Pass to the Valley",   "NW_PASS_01" },
    };
    static const int DevNumberKeys[10] = { KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9 };
    std::string WorldTeleportNearForDev(bool chest, int n, const zVEC3& from);
    void WorldTestLog(json j);
    void HeroStandUp(int hp);
    json WorldPokeForTest(const std::string& what);
    // S / K: nearest chest / door; pressed again within 60 s: the next one from the same start
    static int DevMobKind = -1;
    static int DevMobNext = 0;
    static zVEC3 DevMobFrom;
    static long long DevMobLastMs = 0;
    static int DevSaveSlot = 6;
    static std::string DevLastMessage;
    static long long DevLastMessageMs = 0;

    static void DevReadConfig() {
        DevConfigRead = true;
        DevEnabled = CoopConfig.value("devMenu", false);
        DevSaveSlot = CoopConfig.value("devSaveSlot", 6);
        if (CoopConfig.contains("devMenuKey")) {
            DevKey = ReadConfigKey("devMenuKey", "KEY_F7");
        }
        try {
            if (CoopConfig.contains("devLocations")) {
                DevLocations.clear();
                for (auto& l : CoopConfig["devLocations"]) {
                    if (DevLocations.size() < 9) {
                        DevLocations.push_back({ l[0].get<std::string>(), l[1].get<std::string>() });
                    }
                }
            }
        }
        catch (...) {
            ChatLog("(Gothic Coop) devLocations is malformed, using the default places");
        }
    }

    static void DevSay(const std::string& text) {
        DevLastMessage = text;
        DevLastMessageMs = CurrentMs;
        ChatLog(string(text.c_str()));
    }

    static void DevTeleport(const std::pair<std::string, std::string>& place) {
        auto wayNet = ogame->GetWorld()->wayNet;
        auto wp = wayNet ? wayNet->GetWaypoint(zSTRING(place.second.c_str())) : NULL;
        if (!wp) {
            DevSay("Waypoint not in this world: " + place.second);
            return;
        }
        auto p = wp->pos;
        player->SetCollDet(FALSE);
        player->SetPositionWorld(zVEC3(p[0], p[1] + 50.f, p[2]));
        player->SetCollDet(TRUE);
        DevSay("Teleported to " + place.first);

        json t;
        t["event"] = "dev_teleport";
        t["place"] = place.first;
        t["waypoint"] = place.second;
        if (AutoTestEnabled) {
            AutoTestWrite(t);
        }
    }

    // autotest "devMenuTour": true visits every place, one every 3 s, through the menu's own teleport
    static size_t DevTourNext = 0;
    static long long DevTourLastMs = 0;
    void DevMenuTourForTest() {
        if (!DevConfigRead) {
            DevReadConfig();
        }
        if (DevTourNext >= DevLocations.size() || CurrentMs - DevTourLastMs < 3000) {
            return;
        }
        DevTourLastMs = CurrentMs;
        DevTeleport(DevLocations[DevTourNext++]);
    }

    static oCItem* DevGive(const char* name, int count) {
        int index = parser->GetIndex(name);
        if (index < 0) {
            return NULL;
        }
        auto have = player->IsInInv(index, 1);
        int missing = count - (have ? have->amount : 0);
        if (missing > 0) {
            player->CreateItems(index, missing);
        }
        return player->IsInInv(index, 1);
    }

    // a hero who does not die while something is being tested
    void DevStrongHero() {
        if (player->IsDead()) {
            HeroStandUp(1);
        }
        player->SetAttribute(NPC_ATR_STRENGTH, 250);
        player->SetAttribute(NPC_ATR_DEXTERITY, 250);
        player->SetAttribute(NPC_ATR_HITPOINTSMAX, 2000);
        player->SetAttribute(NPC_ATR_HITPOINTS, 2000);
        player->SetAttribute(NPC_ATR_MANAMAX, 1000);
        player->SetAttribute(NPC_ATR_MANA, 1000);
        for (int talent : { oCNpcTalent::NPC_TAL_1H, oCNpcTalent::NPC_TAL_2H, oCNpcTalent::NPC_TAL_BOW, oCNpcTalent::NPC_TAL_CROSSBOW }) {
            player->hitChance[talent] = 100;
            player->SetTalentSkill(talent, 2);
        }
        for (auto name : { "ITAR_DJG_H", "ITMW_1H_SPECIAL_04", "ITRW_BOW_H_04" }) {
            auto item = DevGive(name, 1);
            if (item && !item->HasFlag(1 << 30)) {    // not worn yet
                player->Equip(item);
            }
        }
        DevGive("ITMW_2H_SPECIAL_04", 1);
        DevGive("ITRW_ARROW", 200);
        DevGive("ITPO_HEALTH_03", 20);
        DevGive("ITPO_MANA_03", 20);
        auto speed = DevGive("ITPO_SPEED", 20);
        DevGive("ITKE_LOCKPICK", 30);
        DevGive("ITMI_GOLD", 5000);
        DevSay("Strong hero: 2000 hit points, best armor and weapons, potions (speed too), gold");
        auto armor = player->GetEquippedArmor();
        auto weapon = player->GetEquippedMeleeWeapon();
        WorldTestLog(json({ { "event", "dev_strong" }, { "hp", player->GetAttribute(NPC_ATR_HITPOINTS) },
            { "armor", armor ? armor->GetInstanceName().ToChar() : "" }, { "weapon", weapon ? weapon->GetInstanceName().ToChar() : "" },
            { "speed", speed ? speed->amount : 0 },
            { "edge", player->protection[oEDamageIndex_Edge] } }));
    }

    void DevMenuLoop() {
        if (!DevConfigRead) {
            DevReadConfig();
        }
        if (!DevEnabled || !player || IsLoadingLevel || IsPlayerTalkingWithAnybody()) {
            return;
        }

        if (zinput->KeyToggled(DevKey)) {
            DevOpen = !DevOpen;
        }

        if (DevOpen) {
            for (int i = 1; i <= (int)DevLocations.size(); i++) {
                if (zinput->KeyToggled(DevNumberKeys[i])) {
                    DevTeleport(DevLocations[i - 1]);
                    DevOpen = false;
                    return;
                }
            }
            for (int kind = 0; kind < 2; kind++) {
                if (zinput->KeyToggled(kind == 0 ? KEY_S : KEY_K)) {
                    if (DevMobKind != kind || CurrentMs - DevMobLastMs > 60000) {
                        DevMobKind = kind;
                        DevMobNext = 0;
                        DevMobFrom = player->GetPositionWorld();
                    }
                    DevMobLastMs = CurrentMs;
                    DevSay(WorldTeleportNearForDev(kind == 0, DevMobNext++, DevMobFrom));
                    DevOpen = false;
                    return;
                }
            }
            // the same save/load the game menu does (with "sharedSaves" the host's goes to everybody);
            // for test copies started with -nomenu, where Esc quits instead of opening the menu
            if (zinput->KeyToggled(KEY_Y)) {
                DevOpen = false;
                ogame->WriteSavegame(DevSaveSlot, TRUE);
                DevSay("Saved into slot " + std::to_string(DevSaveSlot));
                return;
            }
            if (zinput->KeyToggled(KEY_L)) {
                DevOpen = false;
                std::string path = std::string(GothicExeFolderPath) + "\\..\\Saves\\savegame" + std::to_string(DevSaveSlot) + "\\SAVEDAT.SAV";
                if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    DevSay("No save in slot " + std::to_string(DevSaveSlot) + " yet (Y saves)");
                    return;
                }
                DevSay("Loading slot " + std::to_string(DevSaveSlot));
                ogame->LoadSavegame(DevSaveSlot, TRUE);
                return;
            }
            // what walking through the pass does: Khorinis <-> Valley of Mines
            if (zinput->KeyToggled(KEY_V)) {
                DevOpen = false;
                std::string world = zSTRING(ogame->GetGameWorld()->GetWorldFilename()).Upper().ToChar();
                if (world.find("NEWWORLD.ZEN") != std::string::npos) {
                    DevSay("Travelling to the Valley of Mines");
                    ogame->TriggerChangeLevel(zSTRING("OLDWORLD\\OLDWORLD.ZEN"), zSTRING("START_OW_ORETRAIL"));
                }
                else {
                    DevSay("Travelling to Khorinis");
                    ogame->TriggerChangeLevel(zSTRING("NEWWORLD\\NEWWORLD.ZEN"), zSTRING("START_NW_ORETRAIL_OW"));
                }
                return;
            }
            // the script function a story dialog calls to start a chapter
            if (zinput->KeyToggled(KEY_C)) {
                DevOpen = false;
                auto chapter = parser->GetSymbol("KAPITEL");
                auto level = parser->GetSymbol("CURRENTLEVEL");
                int func = parser->GetIndex("B_KAPITELWECHSEL");
                if (!chapter || !level || func < 0 || chapter->single_intdata >= 5) {
                    DevSay("No next chapter to start here");
                    return;
                }
                int next = chapter->single_intdata + 1;
                DevSay("Starting chapter " + std::to_string(next));
                parser->CallFunc(func, next, level->single_intdata);
                return;
            }
            if (zinput->KeyToggled(KEY_U)) {
                auto r = WorldPokeForTest("unlock");
                DevSay(r.value("done", false) ? "Unlocked (" + r.value("mob", std::string()) + "), the others see it unlocked too"
                    : std::string("Nothing locked within 15 m"));
                DevOpen = false;
                return;
            }
            if (zinput->KeyToggled(KEY_G)) {
                DevOpen = false;
                DevStrongHero();
                return;
            }
            if (zinput->KeyToggled(DevNumberKeys[0])) {
                if (player->IsDead()) {
                    HeroStandUp(1);     // hit points alone would leave it lying there
                }
                player->SetAttribute(NPC_ATR_HITPOINTS, player->GetAttribute(NPC_ATR_HITPOINTSMAX));
                player->SetAttribute(NPC_ATR_MANA, player->GetAttribute(NPC_ATR_MANAMAX));
                DevSay("Hit points and mana refilled");
                DevOpen = false;
                return;
            }

            auto font = screen->GetFontName();
            screen->SetFont(zSTRING("Font_Old_10_White_Hi.TGA"));
            screen->SetFontColor(GFX_WHITE);
            int y = 1200;
            screen->Print(300, y, zSTRING("Developer menu (F7 closes)"));
            for (size_t i = 0; i < DevLocations.size(); i++) {
                y += 250;
                screen->Print(300, y, zSTRING((std::to_string(i + 1) + "  " + DevLocations[i].first).c_str()));
            }
            y += 250;
            screen->Print(300, y, zSTRING("0  Refill hit points and mana (gets a fallen hero up)"));
            y += 250;
            screen->Print(300, y, zSTRING("G  Strong hero: 2000 hit points, best armor and weapons"));
            y += 250;
            screen->Print(300, y, zSTRING("S  Nearest chest (again: the next one)"));
            y += 250;
            screen->Print(300, y, zSTRING("K  Nearest door (again: the next one)"));
            y += 250;
            screen->Print(300, y, zSTRING("U  Unlock the nearest locked chest or door (15 m)"));
            y += 250;
            screen->Print(300, y, zSTRING(("Y  Save into slot " + std::to_string(DevSaveSlot) + "    L  Load slot " + std::to_string(DevSaveSlot)).c_str()));
            y += 250;
            screen->Print(300, y, zSTRING("V  Travel: Khorinis / Valley of Mines    C  Start the next chapter"));
            screen->SetFont(font);
        }
        else if (!DevLastMessage.empty() && CurrentMs - DevLastMessageMs < 6000) {
            screen->Print(300, 1200, zSTRING(DevLastMessage.c_str()));
        }
    }
}
