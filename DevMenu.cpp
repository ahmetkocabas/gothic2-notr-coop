namespace GOTHIC_ENGINE {
    // Developer menu for testing: F7 opens a list of places; 1-9 teleports there, 0 refills
    // hit points and mana. Off unless "devMenu": true. Other players see the teleport through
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
    static std::string DevLastMessage;
    static long long DevLastMessageMs = 0;

    static void DevReadConfig() {
        DevConfigRead = true;
        DevEnabled = CoopConfig.value("devMenu", false);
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
            if (zinput->KeyToggled(DevNumberKeys[0])) {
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
            screen->Print(300, y, zSTRING("0  Refill hit points and mana"));
            screen->SetFont(font);
        }
        else if (!DevLastMessage.empty() && CurrentMs - DevLastMessageMs < 3000) {
            screen->Print(300, 1200, zSTRING(DevLastMessage.c_str()));
        }
    }
}
