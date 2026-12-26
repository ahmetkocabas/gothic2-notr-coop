namespace GOTHIC_ENGINE {
    void CoopLog(std::string l)
    {
        std::ofstream CoopLog(GothicCoopLogPath, std::ios_base::app | std::ios_base::out);
        CoopLog << l;
    }

    void ChatLog(string text, zCOLOR color = zCOLOR(255, 255, 255, 255)) {
        GameChat->AddLine(text, color);
    };

    int GetFreePlayerId() {
        LastFreePlayerId += 1;
        return LastFreePlayerId;
    }

    bool IsCoopPlayer(std::string name) {
        string cStringName = name.c_str();
        return cStringName == "HOST" || cStringName.StartWith("FRIEND_");
    }

    bool IsCoopPlayer(string name) {
        return name == "HOST" || name.StartWith("FRIEND_");
    }

    oCItem* CreateCoopItem(int insIndex) {
        return zfactory->CreateItem(insIndex);
    }

    // NPCs within BROADCAST_DISTANCE of any of the centers (the host and every other player),
    // so a player away from the host also gets the NPCs around it, if the host's world has them.
    std::vector<oCNpc*> GetVisibleNpcs(const std::vector<zVEC3>& centers) {
        std::vector<oCNpc*> npcs;
        auto* list = ogame->GetGameWorld()->voblist_npcs->next;

        while (list) {
            auto npc = list->data;
            auto npcPosition = npc->GetPositionWorld();

            if (npc->vobLeafList.GetNum() == 0) {
                list = list->next;
                continue;
            }

            bool nearSomebody = false;
            for (auto& center : centers) {
                if (center.Distance(npcPosition) < BROADCAST_DISTANCE) {
                    nearSomebody = true;
                    break;
                }
            }

            if (nearSomebody) {
                if (!npc->IsAPlayer() && !npc->GetObjectName().StartWith("FRIEND_")) {
                    npcs.push_back(npc);
                }
            }
            list = list->next;
        }

        return npcs;
    }

    float GetHeading(oCNpc* npc)
    {
        float x = *(float*)((DWORD)npc + 0x44);
        float rotx = asin(x) * 180.0f / 3.14f;
        float y = *(float*)((DWORD)npc + 0x64);
        if (y > 0)
        {
            if (x < 0)
                rotx = 360 + rotx;
        }
        else
        {
            if (rotx > 0)
                rotx = 180 - rotx;
            else
            {
                rotx = 180 + rotx;
                rotx = 360 - rotx;
            }
        }
        return rotx;
    };

    int ReadConfigKey(std::string key, string _default) {
        auto stringKey = CoopConfig.contains(key) ?
            string(CoopConfig[key].get<std::string>().c_str()).ToChar() :
            _default;

        return GetEmulationKeyCode(stringKey);
    }

    bool IsPlayerTalkingWithAnybody() {
        return ogame->GetCameraAI()->GetMode().Compare("CAMMODDIALOG");
    }

    bool IsPlayerTalkingWithNpc(zCVob* npc) {
        if (!ogame->GetCameraAI()->GetMode().Compare("CAMMODDIALOG")) {
            return false;
        }

        if (player->talkOther == npc) {
            return true;
        }

        if (ogame->GetCameraAI()->targetVobList.GetNum() > 0) {
            for (int i = 0; i < ogame->GetCameraAI()->targetVobList.GetNum(); i++) {
                auto vob = ogame->GetCameraAI()->targetVobList[i];
                if (npc == vob) {
                    return true;
                }
            }
        }

        return false;
    }

    float GetDistance3D(float aX, float aY, float aZ, float bX, float bY, float bZ)
    {
        float distX = aX - bX;
        float distY = aY - bY;
        float distZ = aZ - bZ;
        return sqrt(distX * distX + distY * distY + distZ * distZ);
    };

    bool IgnoredSyncNpc(zCVob* npc) {
        auto name = npc->GetObjectName();

        for (unsigned int i = 0; i < IgnoredSyncNpcsCount; i++)
        {
            if (strcmp(name.ToChar(), IgnoredSyncNpcs[i]) == 0)
                return true;
        }

        return false;
    }

    void BuildGlobalNpcList() {
        PluginState = "BuildGlobalNpcList";

        auto* list = ogame->GetGameWorld()->voblist_npcs->next;
        auto firstRun = NpcToFirstRoutineWp.size() == 0;

        if (firstRun) {
            auto* rtnList = rtnMan->rtnList.next;
            while (rtnList) {
                auto rtn = rtnList->data;
                if (NpcToFirstRoutineWp.count(rtn->npc) == 0) {
                    NpcToFirstRoutineWp[rtn->npc] = rtn->wpname.ToChar();
                }
                rtnList = rtnList->next;
            }

            while (list) {
                auto npc = list->data;
                NamesCounter[string(npc->GetObjectName())] += 1;
                list = list->next;
            }
        }

        list = ogame->GetGameWorld()->voblist_npcs->next;
        while (list) {
            auto npc = list->data;

            if (npc->IsAPlayer() || npc->GetObjectName().StartWith("FRIEND_") || IgnoredSyncNpc(npc) || NpcToUniqueNameList.count(npc)) {
                list = list->next;
                continue;
            }

            auto objectName = string(npc->GetObjectName());
            CStringA name = "";
            if (NamesCounter[objectName] == 1) {
                name = objectName;
            }
            else {
                auto secondUniquePart = npc->wpname ? string(npc->wpname) : string("UNKNOW");
                if (NpcToFirstRoutineWp.count(npc) > 0 && !NpcToFirstRoutineWp[npc].IsEmpty()) {
                    secondUniquePart = NpcToFirstRoutineWp[npc];
                }
                if (!firstRun) {
                    secondUniquePart = npc->wpname ? string::Combine("DYNAMIC-%s", string(npc->wpname)) : string("DYNAMIC");
                }
                name = string::Combine("%s-%s", string(npc->GetObjectName()), secondUniquePart);
                NamesCounter[name] += 1;
            }

            auto uniqueName = string::Combine("%s-%i", name, NamesCounter[name]);
            UniqueNameToNpcList[uniqueName] = npc;
            NpcToUniqueNameList[npc] = uniqueName;

            list = list->next;
        }
    }

    long long GetCurrentMs() {
        std::chrono::milliseconds ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()
            );

        return ms.count();
    }

    // index of a script AI variable, e.g. "AIV_INVINCIBLE"
    static int GetAivIndex(const char* name, int fallback) {
        zCPar_Symbol* sym = parser->GetSymbol(name);
        if (!sym) {
            return fallback;
        }
        int id;
        sym->GetValue(id, 0);
        return id;
    }

    // BS_SIT and BS_STAND as the engine counts them: SetBodyState takes the number (0..30) and
    // silently ignores the script constant with its flags (65547)
    static const int BODYSTATE_SIT = 11;
    static const int BODYSTATE_STAND = 0;

    // GetBodyState returns the number too
    static bool IsSitting(oCNpc* npc) {
        return npc->GetBodyState() == BODYSTATE_SIT;
    }

    // The talk script of the NPC runs. Before that it may have to stand up (someone who sits and
    // does not see us does), and the talk never starts if we prevent it.
    static bool IsInTalkScript(oCNpc* npc) {
        return npc->state.curState.valid && npc->state.curState.name.CompareI("ZS_TALK");
    }

    // For our scripts someone sits only while it sees us. If it does not, B_AssessTalk makes it stand
    // up first, and without a real bench that sometimes never ends: the talk would not start. Then
    // it counts as standing and gets its seat back when the talk script runs (KeepSeated).
    static void MarkSitting(oCNpc* npc) {
        bool sits = IsInTalkScript(npc) || !player || npc->CanSee(player, 0);
        if (sits != IsSitting(npc)) {
            npc->SetBodyState(sits ? BODYSTATE_SIT : BODYSTATE_STAND);
        }
    }

    // S_BENCH_S1, S_THRONE_S1, S_SIT...: the pose of someone who sits (..._S0 is still standing)
    static bool IsSeatedAni(zCModelAni* ani) {
        if (!ani) {
            return false;
        }
        std::string name = ani->aniName.ToChar();
        if (name.rfind("S_", 0) != 0 || (name.size() > 3 && name.compare(name.size() - 3, 3, "_S0") == 0)) {
            return false;
        }
        for (auto part : { "BENCH", "THRONE", "CHAIR", "_SIT" }) {
            if (name.find(part) != std::string::npos) {
                return true;
            }
        }
        return false;
    }

    static int GetPartyMemberID() {
        zCPar_Symbol* sym = parser->GetSymbol("AIV_PARTYMEMBER");
        if (!sym)
#if ENGINE >= Engine_G2
            return 15;
#else
            return 36;
#endif
        int id;
        sym->GetValue(id, 0);
        return id;
    }

    static int GetFriendDefaultInstanceId() {
        auto instId = parser->GetIndex(FriendInstanceId);

        return instId;
    }
}