// Bits of the game's state words, the modes of the loop and the numbers of the levels.
#pragma once

// g_LoopFlags
enum LoopFlag {
    LOOP_PAUSED         = 0x1,
    LOOP_SLOW           = 0x2,      // a thousandth of the speed
    LOOP_DISPLAYS_OFF   = 0x100,    // no HUD: the player's option (no OPT_DISPLAYS)
    LOOP_NO_HUD         = 0x200,    // no HUD for now: paused, or the start of the level is shown
    LOOP_HANGAR         = 0x1000,   // the hangar's screen is open
    LOOP_HANGAR_START   = 0x2000,   // with LOOP_HANGAR: it is the choice before the level; the scene is not drawn
    LOOP_CUTDELAY       = 0x4000,   // a cutscene starts when g_CutsceneDelay is over
    LOOP_SCRIPTS_WAIT   = 0x8000,   // set with LOOP_CUTDELAY: many commands of the scripts do nothing until then
    LOOP_CUTSCENES      = 0x10000,  // the level's cutscenes only: the demo of the title page and the ending
    LOOP_CUTSCENE_ABORT = 0x20000,  // a key ended that show
    LOOP_NO_SKIP        = 0x40000   // OPT_NO_SKIP: no cutscene can be skipped
};

// g_LoopMode
enum LoopMode {
    LOOPMODE_PLAY     = 0,
    LOOPMODE_PAUSED   = 5,
    LOOPMODE_CUTSCENE = 7
};

// Requests to the game loop (g_LoopRequests). Only the first one is read.
enum LoopEvent {
    LOOPEV_UNPAUSE      = 0x20,
    LOOPEV_CUTSCENE     = 0x40,
    LOOPEV_CUTSCENE_END = 0x80
};

// The bits of g_OptionFlags: the options of the menus, saved with the game (the low byte), and what the passcodes give.
#define OPT_MONO            0x00000001u
#define OPT_AUTO_ROLL       0x00000002u // rolls back when the stick is let go
#define OPT_AUTO_LEVEL      0x00000004u // levels the nose when the stick is let go
#define OPT_FREE_CAMERA     0x00000008u
#define OPT_CROSSHAIRS      0x00000010u
#define OPT_DISPLAYS        0x00000020u // radar and the rest of the HUD
#define OPT_SHOWROOM        0x00000040u // the showroom, with the pictures of the art gallery
#define OPT_SHOWROOM_ART    0x00000080u // the showroom, with the page of the concept art
#define OPT_DEFAULTS        (OPT_AUTO_ROLL | OPT_AUTO_LEVEL | OPT_FREE_CAMERA | OPT_CROSSHAIRS | OPT_DISPLAYS)
#define OPT_OPEN_STORY      0x00000100u // all levels up to LEVEL_BATTLE_FOR_NABOO
#define OPT_OPEN_BONUS1     0x00000200u // and up to each of the bonus levels
#define OPT_OPEN_BONUS2     0x00000400u
#define OPT_OPEN_BONUS3     0x00000800u
#define OPT_PINK            0x00001000u // tints the craft and its light
#define OPT_ALL_CRAFT       0x00002000u // all craft in the hangars, except the three with a bit of their own
#define OPT_ENDLESS_LIVES   0x00004000u
#define OPT_DOUBLE_AMMO     0x00008000u
#define OPT_HARD            0x00010000u // twice the damage by enemies, 0.8 of the player's
#define OPT_SHOW_GALLERY    0x00020000u // opens the gallery at once
#define OPT_NO_SKIP         0x00040000u // LOOP_NO_SKIP
#define OPT_CAR             0x00080000u // a car in place of the Gian speeder
#define OPT_FAST_RELOAD     0x00100000u // the upgrades
#define OPT_ADV_BOMBS       0x00200000u
#define OPT_SEEKERS         0x00800000u // missiles and torpedoes
#define OPT_SEEKER_CLUSTER  0x01000000u
#define OPT_ADV_MISSILES    0x02000000u // and torpedoes
#define OPT_SHOW_CREDITS    0x04000000u // shows the credits at once
#define OPT_AAT             0x08000000u // offered in the hangars
#define OPT_INFILTRATOR     0x10000000u
#define OPT_SWAMP           0x20000000u
#define OPT_DEADLY          0x40000000u // every shot does 1000 damage
#define OPT_ADV_SHIELD      0x80000000u

// g_StartLevel, and the numbers in the names of a level's files. The names are the menu's.
enum LevelId {
    LEVEL_NONE                = 0,
    LEVEL_ESCAPE_FROM_THEED   = 1,
    LEVEL_NEIMOIDIAN_PLUNDER  = 2,
    LEVEL_NABOO_BAYOU         = 3,
    LEVEL_SMUGGLER_ALLIANCE   = 4,
    LEVEL_HUTTS_RETREAT       = 5,
    LEVEL_COMM_4              = 6,      // "Disruption of Comm 4"
    LEVEL_GLACIAL_GRAVE       = 7,
    LEVEL_ANDREVEA_RIVER      = 8,
    LEVEL_SANCTUARY           = 9,
    LEVEL_CAPTAIN_KAEL        = 10,     // "Search for Captain Kael"
    LEVEL_BORVO_THE_HUTT      = 11,
    LEVEL_CAMP_4              = 12,     // "Liberation of Camp 4"
    LEVEL_CAMP_4_PART2        = 13,     // follows at once; not in the menu
    LEVEL_QUEENS_GAMBIT       = 14,
    LEVEL_PANAKAS_DIVERSION   = 15,
    LEVEL_BATTLE_FOR_NABOO    = 16,
    LEVEL_BONUS1              = 17,     // "Trade Federation Secrets"
    LEVEL_BONUS2              = 18,     // "Coruscant Encounter"
    LEVEL_BONUS3              = 19,     // "The Dark Side"
    LEVEL_INTRO               = 20,     // cutscenes only, with the logo
    LEVEL_ENDING              = 21,     // cutscenes only, then the credits
    LEVEL_MENU                = 0x16,   // the menus use the numbers from here on for the size of the texture pool
    LEVEL_LAST                = LEVEL_BATTLE_FOR_NABOO
};
