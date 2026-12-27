namespace GOTHIC_ENGINE {
    enum UpdateType
    {
        SYNC_POS,
        SYNC_HEADING,
        SYNC_ANIMATION,
        SYNC_WEAPON_MODE,
        INIT_NPC,
        DESTROY_NPC,
        SYNC_ATTACKS,
        SYNC_ARMOR,
        SYNC_WEAPONS,
        SYNC_HP,
        SYNC_TIME,
        SYNC_HAND,
        SYNC_MAGIC_SETUP,
        SYNC_SPELL_CAST,
        SYNC_REVIVED,
        SYNC_PROTECTIONS,
        SYNC_PLAYER_NAME,
        PLAYER_DISCONNECT,
        SYNC_TALENTS,
        SYNC_BODYSTATE,
        SYNC_OVERLAYS,
        SYNC_DROPITEM,
        SYNC_TAKEITEM,
        SYNC_STORY,      // shared story: script globals, told infos, quest log (StorySync.cpp)
        DIALOG_START,    // shared dialogs (DialogShare.cpp)
        DIALOG_LINE,
        DIALOG_END,
        DIALOG_CHOICES,
        SYNC_REWARD,     // dialog/quest rewards (RewardShare.cpp)
        WORLD_MOB,       // chests and doors (WorldShare.cpp)
        COOP_SAVE,       // shared saves (SaveShare.cpp)
        COOP_LOAD,
        STORY_RESYNC,
        TIME_SET,        // time and day after a sleep (TimeShare.cpp)
        LEVEL_CHANGE,    // travelling together (LevelShare.cpp)
        NPC_STATE,       // what dialogs do to NPCs, guild (NpcShare.cpp)
        NPC_ATTACK,
        NPC_INSERT,
        ROOM_GUILD,
    };

    struct PlayerHit
    {
        string npcUniqueName;
        float damage;
        oCNpc* npc;
        oCNpc* attacker;
        int isUnconscious;
        bool isDead;
        unsigned long damageMode;
    };

    struct SpellCast
    {
        oCNpc* npc;
        oCNpc* targetNpc;
        string npcUniqueName;
        string targetNpcUniqueName;
    };

    class PeerData
    {
    public:
        string name;
        PeerData() {}
    };
}