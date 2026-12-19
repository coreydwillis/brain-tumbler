#pragma once

#include "sync/sync_types.h"
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <vector>

namespace psycoop {

struct CharacterDefinition {
    CharacterId id = CharacterId::Raz;
    std::string short_name;
    std::string display_name;
    std::string mesh_path;           // Primary verified Psychonauts .plb path inside level/common .ppf
    std::string fallback_mesh_path;  // Secondary verified .plb path (e.g., janitorhintsystem.plb in 49/50 levels)
    std::string npc_idle_anim;       // Optional native NPC idle .jan (used when NPC .plb loads)
    std::string npc_move_anim;       // Optional native NPC walk/run/locomotion .jan (fallback to anims/dartnew/run.jan)
    std::string npc_jump_anim;       // Optional native NPC jump/airborne .jan (fallback to anims/dartnew/jump.jan)
    std::string npc_action_anim;     // Optional native NPC punch/PSI/attack .jan (fallback to Raz's live action anim)
    std::string fallback_idle_anim;  // Optional common.apf fallback idle .jan when primary idle isn't in level .apf
    std::string npc_hurt_anim;       // Native NPC damage/flinch reaction .jan
    std::string npc_emote_anim;      // Native NPC emote/dance/taunt/gesture .jan (triggered on F4/Option+4)
    std::string npc_land_anim;       // Optional native NPC landing .jan
    bool uses_raz_rig = false;       // True only if skeleton matches DartNew (hatRoot_1 / PackRootJ_1)
    float tint_r = 1.0f;             // Fallback SetEntityColor tint when NPC .plb isn't available
    float tint_g = 1.0f;
    float tint_b = 1.0f;
    std::string sfx_select;          // Primary verified CommonVoice/CommonFX cue (fallback)
    std::string sfx_jump;            // Pipe-separated verified character jump vocal/action cues
    std::string sfx_djump;           // Pipe-separated verified character double-jump / aerial cues
    std::string sfx_attack;          // Pipe-separated verified character melee/PSI attack cues
    std::string sfx_ping;            // Pipe-separated verified character waypoint ping cues
    std::string sfx_land;            // Pipe-separated verified character landing cues
    std::string sfx_hurt;            // Pipe-separated verified character hurt/damage vocal cues
    std::string sfx_emote;           // Pipe-separated verified character F4 emote/rally/taunt cues
    std::string voice_banks;         // Pipe-separated streaming .isb voice banks to preload lazily via LoadSoundData
    std::vector<std::string> sfx_spawn_lines; // Randomized spawn/select voice lines (level + common banks)

    std::string joined_spawn_cues() const {
        std::string out;
        for (const auto& cue : sfx_spawn_lines) {
            if (cue.empty()) continue;
            if (!out.empty()) out.push_back('|');
            out += cue;
        }
        if (out.empty()) {
            out = sfx_select.empty() ? "MenuPopup" : sfx_select;
        }
        return out;
    }
};

class CharacterRegistry {
public:
    static const std::vector<CharacterDefinition>& builtins() {
        static const std::vector<CharacterDefinition> kBuiltins = {
            {CharacterId::Raz,             "raz",          "Razputin Aquato",  "characters/dartnew.plb",             "",                                   "",                                    "",                                   "",                                  "",                                    "",                           "",                                     "",                                 "",                              true,  1.00f, 1.00f, 1.00f,
                "GLAA004RA",
                "MeleeAir_Jump|TargetJump",
                "DoubleJumpBubble",
                "raz_melee_swipe|raz_melee_big_swing",
                "Find_PSI|GLRA030RA",
                "FS_Dirt_Land",
                "raz_melee_hit",
                "GLRA055RA|GLRA056RA|GLAA004RA",
                "bbvoice",
                {"GLAA004RA", "GLRA030RA", "GLRA035RA", "GLRA067RA", "GLRA075RA", "GLAG018RA", "GLGO055RA"}},
            {CharacterId::Lili,            "lili",         "Lili Zanotto",     "characters/lili.plb",                "",                                   "anims/lili/lili_waitcycle.jan",       "anims/lili/psycoop_walk.jan",        "anims/lili/psycoop_jump.jan",       "anims/lili/punch.jan",                "",                           "anims/lili/flinch.jan",                "anims/lili/smellflower.jan",       "",                              false, 0.45f, 0.95f, 0.55f,
                "GLGO032LI",
                "TargetJump",
                "DoubleJumpBubble",
                "tb_punch|MeleeFistImpact",
                "ASPR008LI|CALD002LI|GLGO032LI|PsiCard",
                "FS_Leaves_Land|FS_Dirt_Land",
                "MeleeFistImpact",
                "GLGO032LI|GLGO053LI|CADE001LI|ASLV017LI",
                "camavoice|aslbvoice|asvoice|cavoice",
                {"GLGO032LI", "GLGO053LI", "CABC001LI", "CADE001LI", "CADE004LI", "CADE007LI", "CADF001LI", "ASCA073LI", "ASLV017LI"}},
            {CharacterId::Dogen,           "dogen",        "Dogen Boole",      "characters/dogen.plb",               "",                                   "anims/dogen/idle1.jan",               "anims/dogen/runpanic.jan",           "anims/dogen/fall_loop.jan",         "anims/dogen/punch_priority.jan",      "anims/dogen/breathe_posea.jan", "anims/dogen/punchreaction.jan",      "anims/dogen/talk_hand_rt.jan",     "anims/dogen/fall_end.jan",      false, 0.78f, 0.55f, 1.00f,
                "GLGO003DO",
                "TightropeJump",
                "DoubleJumpBubble",
                "BunnyPunch|MeleeFistImpact",
                "CAAD002DO|BBBI123DO|KidsBrain",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "BBBI123DO|CAAD002DO|GLGO003DO",
                "bbvoice|cagpvoice|cavoice",
                {"CAAD002DO", "BBBI112DO", "BBBI123DO", "BBBI120DO", "CAGB003DO", "GLGO003DO"}},
            {CharacterId::SashaNein,       "sasha",        "Sasha Nein",       "characters/sasha.plb",               "",                                   "anims/sasha/sasha_idle1.jan",         "anims/sasha/psycoop_walk.jan",       "anims/sasha/jumpon_reaction.jan",   "anims/sasha/sashapsiblast.jan",       "",                           "anims/sasha/sasha_psiblast_reaction.jan","anims/sasha/sashagesture1.jan",  "",                              false, 0.45f, 0.72f, 1.00f,
                "GLGO020SA",
                "TargetJump",
                "PsiCore|DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "SAFI007SA|CASE007SA|PsiCore",
                "FS_Metal_Land|FS_Dirt_Land",
                "PsiBlast_Impact|MeleeFistImpact",
                "CASE007SA|CAGH029SA|GLGO020SA",
                "aslbvoice|casavoice|asvoice|savoice|cavoice",
                {"CAGH029SA", "CASE007SA", "ASCA063SA", "SAFB011SA", "GLGO020SA", "GLGO021SA", "GLRE000SA"}},
            {CharacterId::MillaVodello,    "milla",        "Milla Vodello",    "characters/milla.plb",               "characters/milla_projection.plb",    "anims/milla/meditate.jan",            "anims/milla/psycoop_walk.jan",       "anims/milla/millatk.jan",           "anims/milla/milla_psiblast.jan",      "anims/milla/idle01.jan",     "anims/milla/milla_psiblast_reaction.jan","anims/milla/milla_danceloop01.jan","",                              false, 1.00f, 0.48f, 0.82f,
                "GLGO022MI",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleePalmBomb|PsiBlast",
                "MINO005MI|MINO014MI|PsiCore|AlertDefault",
                "FS_Carpet_Land|FS_Dirt_Land",
                "PsiBlast_Impact|MeleeFistImpact",
                "ASCA057MI|MINO011MI|MINO014MI|GLGO022MI",
                "mivoice|aslbvoice|asvoice",
                {"MINO001MI", "MINO011MI", "MINO014MI", "ASCA057MI", "MINO005MI", "GLGO022MI", "GLGO023MI"}},
            {CharacterId::FordCruller,     "ford",         "Ford Cruller",     "characters/janitor.plb",             "characters/janitorhintsystem.plb",   "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/pointup.jan",        "",                              false, 0.40f, 0.90f, 0.85f,
                "GLAD000FO",
                "FordIn|TargetJump",
                "FordOut|DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "GLAD000FO|GLAD004FO|FordCall",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLAD000FO|CAJY017FO|GLGO024FO",
                "cavoice|asvoice",
                {"GLAD000FO", "GLAD004FO", "GLAG020FO", "GLGO024FO", "GLAF083FO", "CAJY017FO", "GLAD002FO"}},
            {CharacterId::CoachOleander,   "oleander",     "Coach Oleander",   "characters/coach.plb",               "characters/coach_projection.plb",    "anims/coach/coach_breathe.jan",       "anims/coach/psycoop_walk.jan",       "anims/coach/coach_psiblast_reaction.jan","anims/coach/yourlatesoldier.jan","anims/coach/coach_radioidle1.jan","anims/coach/coach_psiblast_reaction.jan","anims/coach/yourlatesoldier.jan","",                              false, 1.00f, 0.58f, 0.35f,
                "GLGO025CO",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "BBBI036CO|BBBI039CO|AlertDefault",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BBAD036CO|ASCA072CO|BBBI036CO|GLGO025CO",
                "cavoice|bbvoice|cakcvoice|asvoice",
                {"BBBI036CO", "BBAD036CO", "ASCA072CO", "CAMW016CO", "BBAC030CO", "GLGO025CO"}},
            {CharacterId::BoydCooper,      "boyd",         "Boyd Cooper",      "characters/boyd.plb",                "",                                   "anims/boyd/idle1.jan",                "anims/boyd/boydchalk_walk.jan",      "anims/boyd/tk.jan",                 "anims/boyd/firestarting.jan",         "",                           "anims/boyd/flinch.jan",                "anims/boyd/talk.jan",              "",                              false, 0.88f, 0.94f, 1.00f,
                "ASAY008BO",
                "TargetJump",
                "FireBlast|DoubleJumpBubble",
                "FireBlast|MeleeFistImpact",
                "ASBR121BO|ASAY008BO|Clairvoyance",
                "FS_Dirt_Land",
                "FireBlast|MeleeFistImpact",
                "ASAY008BO|ASBR123BO|ASBR188BO",
                "mmvoice|asvoice|asgrvoice",
                {"ASAY008BO", "ASAY015BO", "ASBR121BO", "ASBR185BO", "ASBR123BO"}},
            {CharacterId::StraitjacketRaz, "straitjacket", "Straitjacket Raz", "characters/dart_straightjacket.plb", "characters/bv_raz.plb",              "",                                    "",                                   "",                                  "",                                    "",                           "",                                     "",                                 "",                              true,  0.95f, 0.92f, 0.85f,
                "GLAY005RA",
                "MeleeAir_Jump|TargetJump",
                "DoubleJumpBubble",
                "raz_melee_big_swing|raz_melee_swipe",
                "Clairvoyance|GLAY005RA",
                "FS_Dirt_Land",
                "raz_melee_hit",
                "GLRA052RA|GLRA048RA|GLAY005RA",
                "bbvoice",
                {"GLAY005RA", "GLAN003RA", "GLRA079RA", "GLRA048RA", "GLRA063RA", "GLRA064RA"}},
            {CharacterId::BobbyZilch,      "bobby",        "Bobby Zilch",      "characters/bobbyziltch.plb",         "",                                   "anims/bobby/b_breathe.jan",           "anims/bobby/run.jan",                "anims/bobby/jumpontorail.jan",      "anims/bobby/punch.jan",               "anims/bobby/talk_loop.jan",  "anims/bobby/flinch.jan",               "anims/bobby/a_taunt01.jan",        "",                              false, 0.95f, 0.45f, 0.30f,
                "GLGO015BZ",
                "TightropeJump",
                "DoubleJumpBubble",
                "BunnyPunch|tb_punch",
                "CAEM003BZ|BBBK200BZ|ConfusionGrenadeThrow",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "BBBK200BZ|BBAP004BZ|CAEM003BZ|GLGO015BZ",
                "cavoice|cabhvoice|bbvoice",
                {"BBBK200BZ", "CAEM003BZ", "CAHE021BZ", "BBAP002BZ", "GLGO015BZ"}},
            {CharacterId::Censor,          "censor",       "Censor",           "characters/censorlevel1.plb",        "characters/bv_censorlevel1.plb",     "anims/censor1l/idle1.jan",            "anims/censor1l/run3.jan",            "anims/censor1l/jump_loop.jan",      "anims/censor1l/melee1_scaled.jan",    "",                           "anims/censor1l/damagefront_med.jan",   "anims/censor1l/scold.jan",         "anims/censor1l/jump_end.jan",   false, 0.65f, 0.68f, 0.78f,
                "censor_no1",
                "MeleeAir_Jump|CensorJumpUp",
                "CensorPortalSwoosh|DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "censor_no4|CensorSpawn",
                "Censor1L_JumpLanding_01|Censor2L_JumpLanding_02|FS_Dirt_Land",
                "Censor2L_Damage_01|Censor2L_Damage_02|MeleeFistImpact",
                "censor_no1|censor_no2|censor_no3|CensorPatrol",
                "commonmentalfx|commonmenfxmem",
                {"censor_no1", "censor_no2", "censor_no3", "censor_no4", "CensorSpawn", "CensorPatrol"}},
            {CharacterId::Sheegor,         "sheegor",      "Sheegor (Turtle Lady)", "characters/sheegor.plb",          "",                                   "anims/shegore/posea_breathe.jan",     "anims/shegore/shegore_run.jan",      "anims/shegore/inawe_start.jan",     "anims/shegore/sheegor_threaten_loboto.jan", "anims/shegore/inawe_idleloop.jan", "anims/shegore/posea_scream.jan", "anims/shegore/inawe_yesnod.jan", "",                              false, 0.72f, 0.48f, 0.92f,
                "ASAK001SH",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|PsiBlast",
                "ASAK001SH|ASAK003SH|ASAL000SH",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "ASAK001SH|ASAK003SH|ASAL000SH|ASAL001SH",
                "aslbvoice|asupvoice",
                {"ASAK001SH", "ASAK003SH", "ASAK007SH", "ASAL000SH", "ASAL001SH"}},
            {CharacterId::DrLoboto,        "loboto",       "Dr. Loboto",       "characters/drloboto.plb",            "",                                   "anims/lobato/lobatoposea_breathe.jan","anims/lobato/lobatowalk.jan",        "anims/lobato/turnslowly.jan",       "anims/lobato/talk2.jan",              "anims/lobato/loboto_idle_brainjars.jan", "anims/lobato/loboto_cringe.jan", "anims/lobato/talk1.jan",        "",                              false, 0.42f, 0.92f, 0.56f,
                "ASAI000LO",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "ASAI000LO|ASAI002LO|ASAI004LO",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "ASAI000LO|ASAI001LO|ASAI002LO|ASAI003LO",
                "aslbvoice|asupvoice",
                {"ASAI000LO", "ASAI001LO", "ASAI002LO", "ASAI003LO", "ASAI004LO"}},
            {CharacterId::GMan,            "gman",         "G-Man",            "characters/gman.plb",                "",                                   "anims/gman/arrestsequence_idle.jan",  "anims/gman/walk.jan",                "anims/gman/clippers/flying.jan",    "anims/gman/gun_start.jan",            "anims/gman/riflescan_loop.jan", "anims/gman/gman_diebackflip.jan", "anims/gman/keypad.jan",         "",                              false, 0.52f, 0.62f, 0.72f,
                "MMAB000GM",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "MMAB000GM|MMAB001GM|MMAB002GM",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "MMAB000GM|MMAB001GM|MMAB002GM|MMAB003GM",
                "mmvoice",
                {"MMAB000GM", "MMAB001GM", "MMAB002GM", "MMAB003GM", "MMAB004GM"}},
            {CharacterId::Gloria,          "gloria",       "Gloria Von Gouton","characters/gloria.plb",              "",                                   "anims/gloria/gloriatalka.jan",        "anims/gloria/gloriawalkcycle.jan",   "anims/gloria/asgtsurprise.jan",     "anims/gloria/freakout_grabtrophy.jan","anims/gloria/gloriatalkb.jan", "anims/gloria/asgtsurprise.jan", "anims/gloria/talkangry1.jan",   "",                              false, 0.96f, 0.72f, 0.36f,
                "ASAX002GL",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "ASAX002GL|ASAX004GL|ASAX005GL",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "ASAX002GL|ASAX004GL|ASAX005GL|ASAX006GL",
                "asgrvoice|thvoice",
                {"ASAX002GL", "ASAX004GL", "ASAX005GL", "ASAX006GL", "ASAX007GL"}},
            {CharacterId::FredBonaparte,   "fred",         "Fred Bonaparte",   "characters/fredbonaparte.plb",       "",                                   "anims/fred_bonaparte/fred_wwidle.jan","anims/fred_bonaparte/psycoop_walk.jan","anims/fred_bonaparte/talkdown_start.jan","anims/fred_bonaparte/talkdown_loop.jan","anims/fred_bonaparte/talk_loop.jan","anims/fred_bonaparte/talkdown_end.jan","anims/fred_bonaparte/talk2_loop.jan","",                           false, 0.36f, 0.56f, 0.94f,
                "ASAS001FR",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|PsiBlast",
                "ASAS001FR|ASAS002FR|ASAS004FR",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "ASAS001FR|ASAS002FR|ASAS004FR|ASAS008FR",
                "ascovoice|wwvoice",
                {"ASAS001FR", "ASAS002FR", "ASAS004FR", "ASAS008FR", "ASAT000FR", "WWAB000FR"}},
            {CharacterId::Chloe,           "chloe",        "Chloe Barge",      "characters/chloe.plb",               "",                                   "anims/campkids/idle01.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/hideseeklook1.jan","",                            false, 0.45f, 0.95f, 0.72f,
                "CABG011CH",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|PsiBlast",
                "CABG011CH|CABG013CH|CAGP000CH",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CABG011CH|CABG013CH|CAGP000CH|CAIU000CH",
                "cavoice|cagpvoice|cakcvoice",
                {"CABG011CH", "CABG013CH", "CAGP000CH", "CAIU000CH", "CADL001CH"}},
            {CharacterId::Benny,           "benny",        "Benny Fideleo",    "characters/benny.plb",               "",                                   "anims/benny/breathe.jan",             "anims/benny/run.jan",                "anims/benny/tked.jan",              "anims/benny/punch.jan",               "anims/benny/fishidle.jan",     "anims/benny/psi_react.jan",       "anims/benny/talk.jan",           "",                            false, 0.92f, 0.62f, 0.34f,
                "CAAS022BN",
                "TightropeJump",
                "DoubleJumpBubble",
                "BunnyPunch|MeleeFistImpact",
                "CAAS022BN|CAGB016BN|CAHE010BN",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAAS022BN|CAGB016BN|CAHE010BN|CAAJ001BN",
                "cavoice|cabhvoice|cagpvoice",
                {"CAAS022BN", "CAGB016BN", "CAHE010BN", "CAHE011BN", "CAAJ001BN"}},
            {CharacterId::Maloof,          "maloof",       "Maloof Canola",    "characters/maloof.plb",              "",                                   "anims/campkids/idle01.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/crying_maloof.jan","",                           false, 0.85f, 0.52f, 0.78f,
                "CAHA000MF",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CAHA000MF|CAHA001MF|CAAJ003MF",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAHA000MF|CAHA001MF|CAHA002MF|CAAJ003MF",
                "cavoice|cagpvoice",
                {"CAHA000MF", "CAHA001MF", "CAHA002MF", "CAHA003MF", "CAAJ003MF"}},
            {CharacterId::Mikhail,         "mikhail",      "Mikhail Bulgakov", "characters/mikhail.plb",             "",                                   "anims/campkids/idle02.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance01.jan",     "",                            false, 0.88f, 0.36f, 0.32f,
                "CAAJ002MH",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "CAAJ002MH|CAAJ004MH|CAIC001MH",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAAJ002MH|CAAJ004MH|CAAJ007MH|CAIC001MH",
                "cagpvoice|cavoice",
                {"CAAJ002MH", "CAAJ004MH", "CAAJ007MH", "CAAJ009MH", "CAIC001MH"}},
            {CharacterId::Phoebe,          "phoebe",       "Phoebe Love",      "characters/phoebe.plb",              "",                                   "anims/campkids/idle03.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/drumming_phoebe.jan","",                         false, 0.96f, 0.44f, 0.68f,
                "GLGO041PH",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "GLGO041PH|CADQ000PH|CAGB018PH",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLGO041PH|CADQ000PH|CAGB018PH|CAGN000PH",
                "cavoice|calivoice|cabhvoice",
                {"GLGO041PH", "CADQ000PH", "CADQ002PH", "CAGB018PH", "CAGN000PH"}},
            {CharacterId::Quentin,         "quentin",      "Quentin Hedgemouse","characters/quentin.plb",            "",                                   "anims/campkids/idle01.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dj_quentinscratch.jan","",                       false, 0.34f, 0.84f, 0.96f,
                "GLGO040QU",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "GLGO040QU|CADQ001QU|CAGB019QU",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLGO040QU|CADQ001QU|CAGB019QU|CAGN001QU",
                "cavoice|calivoice|cabhvoice",
                {"GLGO040QU", "CADQ001QU", "CAGB019QU", "CAGN001QU", "CAIX000QU"}},
            {CharacterId::Vernon,          "vernon",       "Vernon Tripe",     "characters/vernon.plb",              "",                                   "anims/campkids/breathe.jan",          "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/idle01.jan",    "anims/campkids/cower01.jan",      "anims/campkids/dance07.jan",     "",                            false, 0.72f, 0.82f, 0.44f,
                "CACT000VE",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CACT000VE|CACT001VE|CAGB000VE",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CACT000VE|CACT001VE|CADY008VE|CAGB000VE",
                "cakcvoice|cavoice|cagpvoice",
                {"CACT000VE", "CACT001VE", "CADY008VE", "CAGB000VE", "CAQT004VE"}},
            {CharacterId::Matador,         "matador",      "El Odio (Matador)","characters/matador.plb",             "",                                   "anims/matador/matador_a_breathe.jan", "anims/matador/matador_a_walk.jan",   "anims/matador/capetwirl_appear.jan","anims/matador/capeout.jan",           "anims/matador/matador_a_breathe.jan","anims/matador/confusion_start.jan","anims/matador/capein.jan",     "",                            false, 0.96f, 0.24f, 0.34f,
                "BVAG000MA",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleePalmBomb|PsiBlast",
                "BVAG000MA|BVAG004MA|BVAG005MA",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "BVAG000MA|BVAG004MA|BVAG005MA|BVAG006MA",
                "bvvoice",
                {"BVAG000MA", "BVAG004MA", "BVAG005MA", "BVAG006MA", "BVAG007MA"}},
            {CharacterId::Napoleon,        "napoleon",     "Napoleon Bonaparte","characters/napoleon.plb",           "",                                   "anims/napoleon/nap_stand_game_idle.jan","anims/napoleon/napoleonchair_walk.jan","anims/napoleon/firestarting.jan","anims/napoleon/napoleon_shoutorders.jan","anims/napoleon/nap_stand_game_breathe.jan","anims/napoleon/damage_standing.jan","anims/napoleon/napoleon_shoutorders.jan","",              false, 0.32f, 0.48f, 0.96f,
                "WWAB007NP",
                "TargetJump",
                "DoubleJumpBubble",
                "FireBlast|MeleeFistImpact",
                "WWAB007NP|WWAB011NP|WWAB012NP",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "WWAB007NP|WWAB011NP|WWAB012NP|WWAC000NP",
                "wwvoice|ascovoice",
                {"WWAB007NP", "WWAB011NP", "WWAB012NP", "WWAB013NP", "WWAC000NP"}},
            {CharacterId::VelvetopiaRaz,   "bvraz",        "Velvetopia Raz",    "characters/bv_raz.plb",             "characters/dartnew.plb",             "",                                    "",                                   "",                                  "",                                    "",                           "",                                     "",                                 "",                              true,  0.98f, 0.28f, 0.88f,
                "GLAA004RA",
                "MeleeAir_Jump|TargetJump",
                "DoubleJumpBubble",
                "raz_melee_big_swing|raz_melee_swipe",
                "Find_PSI|GLRA030RA",
                "FS_Dirt_Land",
                "raz_melee_hit",
                "GLRA055RA|GLRA056RA|GLRA067RA|GLAA004RA",
                "bvvoice|bbvoice",
                {"GLRA067RA", "GLRA075RA", "GLAA004RA", "GLRA030RA", "GLRA035RA", "GLGO055RA"}},
            {CharacterId::NinjaFord,       "ninjaford",    "Ninja Ford",        "characters/janitorninja.plb",       "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/pointup.jan",        "",                              false, 0.22f, 0.86f, 0.72f,
                "GLAD000FO",
                "FordIn|TargetJump",
                "FordOut|DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "GLAD000FO|GLAD004FO|FordCall",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLAD000FO|GLAG020FO|CAJY017FO|GLGO024FO",
                "cavoice|asvoice",
                {"GLAD000FO", "GLAD004FO", "GLAG020FO", "GLGO024FO", "GLAF083FO", "CAJY017FO"}},
            {CharacterId::ChefFord,        "chefford",     "Chef Ford",         "characters/janitorcook.plb",        "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/pointup.jan",        "",                              false, 0.96f, 0.94f, 0.86f,
                "GLAD004FO",
                "FordIn|TargetJump",
                "FordOut|DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "GLAD004FO|GLAD000FO|FordCall",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLAD004FO|GLAD002FO|GLGO024FO|GLAD000FO",
                "cavoice|calivoice",
                {"GLAD004FO", "GLAD002FO", "GLGO024FO", "GLAD000FO", "CAJY017FO"}},
            {CharacterId::YoungOleander,   "kidcoach",     "Young Oleander",    "characters/kidcoach.plb",           "characters/coach.plb",               "anims/kid_coach/kidcoach_idle.jan",   "anims/kid_coach/kidcoach_run.jan",   "anims/kid_coach/fly_loop.jan",      "anims/kid_coach/kidcoach_chase_bunny.jan","anims/kid_coach/kidcoach_breathe.jan","anims/kid_coach/kidcoach_psiblast_reaction.jan","anims/kid_coach/kidcoach_talk.jan","",               false, 0.92f, 0.46f, 0.28f,
                "MCAA000OL",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "MCAA000OL|MCAA001OL|MCAA002OL",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "MCAA000OL|MCAA001OL|MCAA002OL|MCAB003OL",
                "mcvoice|bbvoice",
                {"MCAA000OL", "MCAA001OL", "MCAA002OL", "MCAB003OL", "MCAB009OL", "MCAB011OL"}},
            {CharacterId::ElCobra,         "cobra",        "El Cobra (Luchador)","characters/luchalibre_cobra.plb",  "characters/matador.plb",             "anims/luchalibre/cobraidle1.jan",     "anims/luchalibre/cobrawalk.jan",     "anims/luchalibre/cobraattack1_start.jan","anims/luchalibre/cobramelee1.jan", "anims/luchalibre/cobraidle1.jan","anims/luchalibre/cobraattack1_end.jan","anims/luchalibre/cobraattack1_strike.jan","",                      false, 0.24f, 0.88f, 0.42f,
                "BVAE000CB",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVAE000CB|BVAE001CB|BVAE002CB",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVAE000CB|BVAE001CB|BVAE002CB|BVAE003CB",
                "bvvoice",
                {"BVAE000CB", "BVAE001CB", "BVAE002CB", "BVAE003CB", "BVAE004CB", "BVAE005CB"}},
            {CharacterId::Butcher,         "butcher",      "The Butcher",       "characters/butcher.plb",            "",                                   "anims/butcher/butcher_breathe.jan",   "anims/butcher/walk.jan",             "anims/butcher/cleaverpulloutofground.jan","anims/butcher/sliceholeintent.jan","anims/butcher/butcher_breathe.jan","anims/butcher/butcher_death.jan",  "anims/butcher/butcher_bellylaugh.jan","",                         false, 0.86f, 0.24f, 0.24f,
                "MCAE000BU",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "MCAE000BU|MCAE001BU|MCAE002BU",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "MCAE000BU|MCAE001BU|MCAE002BU|MCAE003BU",
                "mcvoice",
                {"MCAE000BU", "MCAE001BU", "MCAE002BU", "MCAE003BU", "MCAE004BU", "MCAE005BU"}},
            {CharacterId::CasualFred,      "fredtshirt",   "Casual Fred (Unused)","characters/fredbonaparte_tshirt.plb","characters/fredbonaparte.plb",    "anims/fred_bonaparte/fred_wwidle.jan","anims/fred_bonaparte/psycoop_walk.jan","anims/fred_bonaparte/talkdown_start.jan","anims/fred_bonaparte/talk_loop.jan","anims/fred_bonaparte/fred_wwidle.jan","anims/fred_bonaparte/talkdown_end.jan","anims/fred_bonaparte/talk2_loop.jan","",                   false, 0.72f, 0.84f, 0.96f,
                "WWAB000FR",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "WWAB000FR|WWAB001FR|WWAB002FR",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "WWAB000FR|WWAB001FR|WWAB002FR|WWAB003FR",
                "wwvoice|ascovoice",
                {"WWAB000FR", "WWAB001FR", "WWAB002FR", "WWAB003FR", "WWAB004FR", "ASAS001FR"}},
            {CharacterId::Crystal,         "crystal",      "Crystal Flowers",   "characters/crystal.plb",            "",                                   "anims/campkids/idle02.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance01.jan",       "",                            false, 0.98f, 0.56f, 0.82f,
                "CADG001CF",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CADG001CF|CAEL007CF|CAGB011CF",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CADG001CF|CAEL007CF|CAGB011CF|CAGC011CF",
                "camavoice|cavoice|cakcvoice|carevoice",
                {"CADG001CF", "CAEL007CF", "CAGB011CF", "CAGC011CF", "CAGD011CF", "CAIQ007CF"}},
            {CharacterId::Elton,           "elton",        "Elton Fir",         "characters/elton.plb",              "",                                   "anims/campkids/idle01.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance07.jan",       "",                            false, 0.44f, 0.86f, 0.62f,
                "CAGB002EL",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CAGB002EL|CAGC002EL|CAGW000EL",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAGB002EL|CAGC002EL|CAGD002EL|CAGW000EL",
                "cavoice|cagpvoice|cabhvoice",
                {"CAGB002EL", "CAGC002EL", "CAGD002EL", "CAGW000EL", "CAGW001EL", "CAGW002EL"}},
            {CharacterId::Nils,            "nils",         "Nils Lutefisk",     "characters/nils.plb",               "",                                   "anims/campkids/idle03.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance01.jan",       "",                            false, 0.56f, 0.72f, 0.96f,
                "CABG010NI",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CABG010NI|CABG012NI|CACV001NI",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CABG010NI|CABG012NI|CABG014NI|CACV001NI",
                "cagpvoice|cakcvoice|cavoice",
                {"CABG010NI", "CABG012NI", "CABG014NI", "CABG016NI", "CACV001NI", "CACV002NI"}},
            {CharacterId::JT,              "jt",           "J.T. Hoofburger",   "characters/jt.plb",                 "",                                   "anims/campkids/idle01.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance07.jan",       "",                            false, 0.92f, 0.68f, 0.34f,
                "CADI000JT",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CADI000JT|CADI005JT|CAFK000JT",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CADI000JT|CADI005JT|CADJ001JT|CAFK000JT",
                "cagpvoice|cakcvoice|cavoice",
                {"CADI000JT", "CADI005JT", "CADJ001JT", "CADJ003JT", "CAFK000JT", "CAFK001JT"}},
            {CharacterId::Kitty,           "kitty",        "Kitty Bubai",       "characters/kitty.plb",              "",                                   "anims/campkids/idle02.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance01.jan",       "",                            false, 0.96f, 0.42f, 0.72f,
                "CACO002KI",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CACO002KI|CACO008KI|CAIL000KI",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CACO002KI|CACO008KI|CACO011KI|CAIL000KI",
                "camavoice|cakcvoice|cavoice",
                {"CACO002KI", "CACO008KI", "CACO011KI", "CAIL000KI", "CAIL001KI", "CAGB005KI"}},
            {CharacterId::Franke,          "franke",       "Franke Athens",     "characters/franke.plb",             "",                                   "anims/campkids/idle03.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance07.jan",       "",                            false, 0.72f, 0.48f, 0.96f,
                "CACO003FA",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CACO003FA|CACO006FA|CAIN000FA",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CACO003FA|CACO006FA|CACO009FA|CAIN000FA",
                "camavoice|cakcvoice|cavoice",
                {"CACO003FA", "CACO006FA", "CACO009FA", "CAIN000FA", "CAIN001FA", "CAGB006FA"}},
            {CharacterId::Clem,            "clem",         "Clem Foote",        "characters/clem.plb",               "",                                   "anims/campkids/idle01.jan",           "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",      "anims/campkids/dance01.jan",       "",                            false, 0.36f, 0.88f, 0.78f,
                "CADG000CM",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CADG000CM|CADG002CM|CAGB010CM",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CADG000CM|CADG002CM|CAEL006CM|CAGB010CM",
                "camavoice|cavoice|cabhvoice",
                {"CADG000CM", "CADG002CM", "CAEL006CM", "CAGB010CM", "CAGC010CM", "CAGD010CM"}},
            {CharacterId::ScoutmasterFord, "scoutford",    "Scoutmaster Ford",  "characters/janitorscoutmaster.plb", "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_scout.jan",       "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/pointup.jan",        "",                              false, 0.62f, 0.84f, 0.44f,
                "GLAD000FO",
                "FordIn|TargetJump",
                "FordOut|DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "GLAD000FO|GLAD004FO|FordCall",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLAD000FO|GLAD004FO|GLAG020FO|CAJY017FO",
                "cavoice|asvoice",
                {"GLAD000FO", "GLAD004FO", "GLAG020FO", "GLGO024FO", "CAJY017FO"}},
            {CharacterId::AdmiralFord,     "skipperford",  "Admiral Ford",      "characters/janitorskipper.plb",     "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/pointup.jan",        "",                              false, 0.28f, 0.64f, 0.96f,
                "GLGO024FO",
                "FordIn|TargetJump",
                "FordOut|DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "GLAD004FO|GLAD000FO|FordCall",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "GLGO024FO|GLAD002FO|GLAD000FO|GLAF083FO",
                "cavoice|cabhvoice",
                {"GLGO024FO", "GLAD002FO", "GLAD000FO", "GLAF083FO", "CAJY017FO"}},
            {CharacterId::ElTiger,         "tiger",        "El Tiger (Luchador)","characters/luchalibre_tiger.plb",  "characters/matador.plb",             "anims/luchalibre/luchalibretigerstance.jan","anims/luchalibre/tigerwalk.jan","anims/luchalibre/tigerattack1_start.jan","anims/luchalibre/tigercrouch_swipe.jan","anims/luchalibre/tigercrouch.jan","anims/luchalibre/headpunch.jan","anims/luchalibre/armsraised.jan",  "",                              false, 0.98f, 0.62f, 0.18f,
                "BVTI000TI",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVTI000TI|BVTI001TI|BVTI002TI",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVTI000TI|BVTI001TI|BVTI002TI|BVTR000TI",
                "bvvoice",
                {"BVTI000TI", "BVTI001TI", "BVTI002TI", "BVTI003TI", "BVTI007TI", "BVTR000TI"}},
            {CharacterId::ElDragon,        "dragon",       "El Dragon (Luchador)","characters/luchalibre_dragon.plb","characters/matador.plb",             "anims/luchalibre/dragonidle1.jan",    "anims/luchalibre/dragonwalk.jan",    "anims/luchalibre/dragonattack_start.jan","anims/luchalibre/dragonmelee1.jan","anims/luchalibre/luchalibredragonstance.jan","anims/luchalibre/headpunch.jan","anims/luchalibre/berserker.jan",   "",                              false, 0.96f, 0.28f, 0.28f,
                "BVAC002DR",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVAC002DR|BVDI000DR|BVDI001DR",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVAC002DR|BVDI000DR|BVDI001DR|BVDI002DR",
                "bvvoice",
                {"BVAC002DR", "BVAC007DR", "BVDI000DR", "BVDI001DR", "BVDI002DR", "BVWU003DR"}},
            {CharacterId::ElEagle,         "eagle",        "El Eagle (Luchador)","characters/luchalibre_eagle.plb", "characters/matador.plb",             "anims/luchalibre/eagleidle1.jan",     "anims/luchalibre/eaglewalk.jan",     "anims/luchalibre/eagleattack1_start.jan","anims/luchalibre/eaglemelee1.jan","anims/luchalibre/eagleidle1.jan","anims/luchalibre/headpunch.jan",  "anims/luchalibre/armsraised.jan",  "",                              false, 0.96f, 0.86f, 0.28f,
                "BVEI000EA",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVEI000EA|BVEI001EA|BVWU006EA",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVEI000EA|BVEI001EA|BVWU006EA",
                "bvvoice",
                {"BVEI000EA", "BVEI001EA", "BVWU006EA"}},
            {CharacterId::Edgar,           "edgar",        "Edgar Teglee",      "characters/edgarteglee.plb",        "",                                   "anims/edgar_teglee/edgar_paint_cycle.jan","anims/edgar_teglee/psycoop_walk.jan","anims/edgar_teglee/edgar_paint_to_posea.jan","anims/edgar_teglee/edgar_dialogue.jan","anims/edgar_teglee/edgar_generictalk_standinga.jan","anims/edgar_teglee/edgar_paint_to_posea.jan","anims/edgar_teglee/edgar_generictalk_standinga.jan","",false, 0.88f, 0.34f, 0.62f,
                "ASAW000ED",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "ASAW000ED|ASAW001ED|ASAW002ED",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "ASAW000ED|ASAW001ED|ASAW002ED|ASAW003ED",
                "ascovoice|bvvoice",
                {"ASAW000ED", "ASAW001ED", "ASAW002ED", "ASAW003ED", "ASAW004ED", "ASAW005ED"}},
            {CharacterId::Crispin,         "crispin",      "Crispin Whytehead", "characters/crispenwhitehead.plb",   "",                                   "anims/orderly/ord_pose.jan",         "anims/orderly/ord_run.jan",          "anims/orderly/ord_onemoment.jan",   "anims/orderly/ord_kick_game.jan",     "anims/orderly/ord_walk.jan",   "anims/orderly/crispin_psiblast_reaction.jan","anims/orderly/ord_taunt.jan",       "",                              false, 0.82f, 0.90f, 0.96f,
                "ASCD001CR",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "ASCD001CR|ASCD002CR|ASCD003CR",
                "FS_Metal_Land|FS_Dirt_Land",
                "MeleeFistImpact",
                "ASCD001CR|ASCD002CR|ASCD004CR|ASCD005CR",
                "ascovoice",
                {"ASCD001CR", "ASCD002CR", "ASCD003CR", "ASCD004CR", "ASCD005CR", "ASCD006CR"}},
            {CharacterId::Becky,           "becky",        "Becky (Stagehand)", "characters/becky.plb",              "",                                   "anims/becky/breath_pose01.jan",      "anims/becky/walk_loop.jan",          "anims/becky/flail_loop.jan",        "anims/becky/gesture02.jan",           "anims/becky/gesture01.jan",    "anims/becky/flinch.jan",               "anims/becky/breakdown.jan",         "",                              false, 0.70f, 0.56f, 0.92f,
                "THAA000BE",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "THAA000BE|THAA001BE|THAA003BE",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "THAA000BE|THAA001BE|THAA003BE|THAA004BE",
                "thvoice",
                {"THAA000BE", "THAA001BE", "THAA003BE", "THAA004BE", "THAA005BE", "THAA007BE"}},
            {CharacterId::Jasper,          "jasper",       "Jasper Rolls (Critic)","characters/jasper.plb",            "",                                   "anims/jasper/breathidle.jan",        "anims/jasper/flyidle.jan",           "anims/jasper/falling.jan",          "anims/jasper/shoot.jan",              "anims/jasper/breathidle_2.jan","anims/jasper/damage.jan",              "anims/jasper/talk_angry.jan",       "anims/jasper/impact.jan",       false, 0.90f, 0.64f, 0.36f,
                "THAA010JA",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "THAA010JA|THAA013JA|THBF007JA",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "THAA010JA|THAA013JA|THBF007JA|THBF008JA",
                "thvoice",
                {"THAA010JA", "THAA013JA", "THBF007JA", "THBF008JA", "THBF009JA", "THBF010JA"}},
            {CharacterId::Phantom,         "phantom",      "The Phantom",       "characters/phantom.plb",            "",                                   "anims/phantom/phantom_breathe.jan",  "anims/phantom/psycoop_walk.jan",     "anims/phantom/blocklight_loop.jan", "anims/phantom/phantomattack.jan",     "anims/phantom/phantom_breathe.jan","anims/phantom/deflect.jan",        "anims/phantom/thbv001pt.jan",       "",                              false, 0.62f, 0.28f, 0.78f,
                "THBN000PT",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "THBN000PT|THBN001PT|THBN002PT",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "THBN000PT|THBN001PT|THBN002PT|THBN003PT",
                "thvoice",
                {"THBN000PT", "THBN001PT", "THBN002PT", "THBN003PT", "THBN004PT", "THBN005PT"}},
            {CharacterId::DenMother,       "denmother",    "Den Mother",        "characters/denmother.plb",          "",                                   "anims/denmother/dm_combatidle.jan",  "anims/denmother/psycoop_walk.jan",   "anims/denmother/jump_loop.jan",     "anims/denmother/dm_throwgodseye.jan", "anims/denmother/combat_talkidle.jan","anims/denmother/dm_damage.jan",  "anims/denmother/talk2.jan",         "anims/denmother/jump_end.jan",  false, 0.86f, 0.34f, 0.56f,
                "MMAP000DM",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeleePalmBomb|MeleeFistImpact",
                "MMAP000DM|MMAP001DM|MMAP002DM",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "MMAP000DM|MMAP001DM|MMAP002DM|MMAP003DM",
                "mmvoice",
                {"MMAP000DM", "MMAP001DM", "MMAP002DM", "MMAP003DM", "MMAP004DM", "MMAP005DM"}},
            {CharacterId::RainbowSquirt,   "squirt",       "Rainbow Squirt",    "characters/rainbowsquirt.plb",      "",                                   "anims/rainbow_squirts/idle1.jan",    "anims/rainbow_squirts/walk.jan",     "anims/rainbow_squirts/jumpfromwindow.jan","anims/rainbow_squirts/snipe.jan","anims/rainbow_squirts/idle2.jan","anims/rainbow_squirts/psireaction_combined.jan","anims/rainbow_squirts/whisper.jan","",                         false, 0.34f, 0.86f, 0.52f,
                "MMAG000RS",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "MMAG000RS|MMAG003RS|MMAG005RS",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "MMAG000RS|MMAG003RS|MMAG005RS|MMAG006RS",
                "mmvoice",
                {"MMAG000RS", "MMAG003RS", "MMAG005RS", "MMAG006RS", "MMAG007RS", "MMAG008RS"}},
            {CharacterId::Kochamara,       "kochamara",    "Kochamara (Ultra Coach)","characters/ultracoach.plb",    "characters/coach.plb",               "anims/ultracoach/ultracoachbreathe.jan","anims/ultracoach/ultracoachshufflefwd.jan","anims/ultracoach/ultracoachflycycle.jan","anims/ultracoach/ultracoachkick.jan","anims/ultracoach/kungfuposea.jan","anims/ultracoach/ultracoachdamaged.jan","anims/ultracoach/kungfuposeb.jan","",                         false, 0.98f, 0.32f, 0.22f,
                "LOAA001CO",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "LOAA001CO|LOAA002CO|LOAA003CO",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "LOAA001CO|LOAA002CO|LOAD001CO|LOAD002CO",
                "lovoice",
                {"LOAA001CO", "LOAA002CO", "LOAA003CO", "LOAA004CO", "LOAD001CO", "LOAD002CO"}},
            {CharacterId::KnifeThrower,    "knifethrower", "Knife Thrower",     "characters/knifethrower.plb",       "",                                   "anims/knifethrower/breathe_idle.jan","anims/knifethrower/walk.jan",        "anims/knifethrower/kickattack.jan", "anims/knifethrower/attack.jan",       "anims/knifethrower/scratch_head_idle.jan","anims/knifethrower/damagefront.jan","anims/knifethrower/coughupsword.jan","",                        false, 0.94f, 0.44f, 0.36f,
                "MCAE000BU",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "MCAE000BU|MCAE001BU|AlertDefault",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "MCAE000BU|MCAE001BU|MCAE002BU",
                "mcvoice",
                {"MCAE000BU", "MCAE001BU", "MCAE002BU", "MCAE003BU"}},
            {CharacterId::EvilAugustus,    "augustus",     "Augustus Aquato",   "characters/razdad_evil.plb",        "",                                   "anims/razdad/evildad_breathe.jan",   "anims/razdad/psycoop_walk.jan",      "anims/razdad/evildad_jump_loop.jan","anims/razdad/evildad_juggle_throw.jan","anims/razdad/evildad_lookaround.jan","anims/razdad/evildad_unfold.jan","anims/razdad/evildad_juggle_loop.jan","anims/razdad/evildad_jump_end.jan",false, 0.88f, 0.24f, 0.42f,
                "CAMM005EV",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "CAMM005EV|MCAJ006EV|MCAJ007EV",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "CAMM005EV|MCAJ006EV|MCAJ007EV|MCAJ009EV",
                "mcvoice",
                {"CAMM005EV", "MCAJ006EV", "MCAJ007EV", "MCAJ009EV"}},
            {CharacterId::DemonBunny,      "demonbunny",   "Meat Circus Bunny", "characters/bunnydemon.plb",         "",                                   "anims/bunnydemon/idle.jan",          "anims/bunnydemon/flamingrun.jan",    "anims/bunnydemon/airspin_loop.jan", "anims/bunnydemon/attack.jan",         "anims/bunnydemon/idle.jan",    "anims/bunnydemon/damagefront.jan",     "anims/bunnydemon/taunt.jan",        "",                              false, 0.98f, 0.42f, 0.56f,
                "FireBlast",
                "TightropeJump",
                "DoubleJumpBubble",
                "BunnyPunch|FireBlast",
                "MCAA000OL|FireBlast|AlertDefault",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "MCAA000OL|MCAA001OL|MCAA002OL",
                "mcvoice",
                {"MCAA000OL", "MCAA001OL", "MCAA002OL", "FireBlast"}},
            {CharacterId::BurlyCensor,     "burlycensor",  "Burly Censor",      "characters/burlycensor.plb",        "characters/censorlevel1.plb",        "anims/censor1l/burly_idle.jan",      "anims/censor1l/burly_walk.jan",      "anims/censor1l/burly_jumpup_start.jan","anims/censor1l/burly_overheadattack.jan","anims/censor1l/burly_idle.jan","anims/censor1l/burly_damagefront.jan","anims/censor1l/burly_scold.jan",    "anims/censor1l/burly_jumpup_end.jan",false, 0.92f, 0.20f, 0.26f,
                "censor_no4",
                "MeleeAir_Jump|CensorJumpUp",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "censor_no4|CensorSpawn",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "Censor2L_Damage_01|Censor2L_Damage_02|MeleeFistImpact",
                "censor_no4|censor_no1|CensorPatrol",
                "commonmentalfx|commonmenfxmem",
                {"censor_no4", "censor_no1", "censor_no2", "censor_no3", "CensorSpawn", "CensorPatrol"}},
            {CharacterId::BulldogPainter,  "bulldog",      "Bulldog Painter",   "characters/bvpainterbulldog.plb",   "",                                   "anims/streetpainters/breath.jan",    "anims/streetpainters/run_bulldog.jan","anims/streetpainters/paint_bulldog_jump.jan","anims/streetpainters/recommend1.jan","anims/streetpainters/idle2.jan","anims/streetpainters/psiblast_reaction.jan","anims/streetpainters/paint_loop1.jan","",                        false, 0.92f, 0.54f, 0.34f,
                "BVAM000BD",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "BVAM000BD|BVAM001BD|BVAM002BD",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "BVAM000BD|BVAM001BD|BVBI000BD|BVBI001BD",
                "bvvoice",
                {"BVAM000BD", "BVAM001BD", "BVAM002BD", "BVBI000BD", "BVBI001BD", "BVBI002BD"}},
            {CharacterId::HeartyKnight,    "knight",       "Hearty Knight",     "characters/ww_heartyknight.plb",    "",                                   "anims/ww_pieces/idle.jan",           "anims/ww_pieces/walk.jan",           "anims/ww_pieces/hop.jan",           "anims/ww_pieces/fight_loop.jan",      "anims/ww_pieces/idle.jan",     "anims/ww_pieces/wobble.jan",           "anims/ww_pieces/talk1.jan",         "",                              false, 0.78f, 0.82f, 0.90f,
                "WWAJ001KN",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleeFistImpact",
                "WWAJ001KN|WWAJ004KN|WWAJ006KN",
                "FS_Metal_Land|FS_Dirt_Land",
                "MeleeFistImpact",
                "WWAJ001KN|WWAJ004KN|WWAQ001KN|WWAQ002KN",
                "wwvoice",
                {"WWAJ001KN", "WWAJ004KN", "WWAJ006KN", "WWAQ001KN", "WWAQ002KN", "WWAQ003KN"}},
            {CharacterId::Milka,           "milka",        "Milka Phage",       "characters/milka.plb",              "",                                   "anims/campkids/idle02.jan",          "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",           "anims/campkids/dance01.jan",        "",                              false, 0.64f, 0.42f, 0.88f,
                "CAEX000MP",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CAEX000MP|CAGB004MP|CAGC004MP",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAEX000MP|CAGB004MP|CAGC004MP|CAGD004MP",
                "cavoice",
                {"CAEX000MP", "CAGB004MP", "CAGC004MP", "CAGD004MP"}},
            {CharacterId::Chops,           "chops",        "James Chops",       "characters/chops.plb",              "",                                   "anims/campkids/idle01.jan",          "anims/campkids/run01.jan",           "anims/campkids/jumpjoy01.jan",      "anims/campkids/angry_phoebe.jan",     "anims/campkids/breathe.jan",   "anims/campkids/cower01.jan",           "anims/campkids/dance07.jan",        "",                              false, 0.94f, 0.62f, 0.40f,
                "CAAX040CP",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CAAX040CP|CABE002CP|CAGB013CP",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAAX040CP|CABE002CP|CABE005CP|CAIT000CP",
                "cakcvoice|cavoice",
                {"CAAX040CP", "CABE002CP", "CABE005CP", "CAHW001CP", "CAGB013CP", "CAIT000CP"}},
        };
        return kBuiltins;
    }

    // Selects a distinct verified animation for each of the 8 Emote Wheel slots (0..7)
    // matching the character's exact skeleton (Raz rig vs Campkids vs unique NPC rig).
    static std::string select_emote_anim(const CharacterDefinition& cdef, int slot) {
        const int s = ((slot % 8) + 8) % 8;
        if (cdef.uses_raz_rig) {
            static constexpr const char* kRazEmotes[8] = {
                "anims/dartnew/idle_bowandwave.jan",      // 0: Wave
                "anims/dartnew/dance02.jan",              // 1: Cheer
                "anims/dartnew/etherdance.jan",           // 2: Dance
                "anims/dartnew/rail_taunt_spineja_1.jan", // 3: Taunt ("Eh, eh-eh!")
                "anims/dartnew/dance01.jan",              // 4: Laugh
                "anims/dartnew/gogglesup_spineja.jan",    // 5: Help
                "anims/dartnew/givecard_idle.jan",        // 6: Follow
                "anims/dartnew/kissbrain_idle.jan",       // 7: GG
            };
            return kRazEmotes[s];
        }
        const bool is_campkid = (cdef.npc_move_anim.find("anims/campkids/") != std::string::npos);
        if (is_campkid) {
            switch (s) {
                case 0: return cdef.npc_emote_anim.empty() ? "anims/campkids/hideseeklook1.jan" : cdef.npc_emote_anim;
                case 1: return "anims/campkids/jumpjoy01.jan";
                case 2: return "anims/campkids/dance01.jan";
                case 3: return "anims/campkids/angry_phoebe.jan";
                case 4: return "anims/campkids/dance07.jan";
                case 5: return "anims/campkids/cower01.jan";
                case 6: return "anims/campkids/hideseeklook1.jan";
                case 7: return cdef.npc_emote_anim.empty() ? "anims/campkids/dance01.jan" : cdef.npc_emote_anim;
                default: break;
            }
        }
        if (cdef.id == CharacterId::BobbyZilch && s == 3) {
            return "anims/bobby/a_taunt01.jan"; // Iconic Bobby Zilch mocking taunt ("Eh, eh-heh!")
        }
        // Unique NPC skeleton: rotate through verified native gesture/action/jump/hurt/emote .jan files
        const std::string primary_emote = !cdef.npc_emote_anim.empty() ? cdef.npc_emote_anim : cdef.npc_idle_anim;
        const std::string action = !cdef.npc_action_anim.empty() ? cdef.npc_action_anim : primary_emote;
        const std::string jump = !cdef.npc_jump_anim.empty() ? cdef.npc_jump_anim : primary_emote;
        const std::string hurt = !cdef.npc_hurt_anim.empty() ? cdef.npc_hurt_anim : primary_emote;
        switch (s) {
            case 0: return primary_emote; // Wave
            case 1: return jump;          // Cheer
            case 2: return primary_emote; // Dance
            case 3: return action;        // Taunt
            case 4: return primary_emote; // Laugh
            case 5: return hurt;          // Help
            case 6: return action;        // Follow
            case 7: return primary_emote; // GG
            default: return primary_emote;
        }
    }

    // Selects a distinct character-specific voice cue for each Emote Wheel slot (0..7).
    static std::string select_emote_voice_cue(const CharacterDefinition& cdef, int slot) {
        const int s = ((slot % 8) + 8) % 8;
        // Signature "Eh, eh-eh!" mocking taunt voice lines for Bobby Zilch & Raz (bbvoice.isb)
        if (s == 3) {
            if (cdef.id == CharacterId::BobbyZilch) return "BBLI009BZ";
            if (cdef.uses_raz_rig) return "BBAP008RA";
        }
        std::vector<std::string> pool;
        auto push_pipe = [&](const std::string& pipe_str) {
            std::size_t start = 0;
            while (start < pipe_str.size()) {
                const std::size_t bar = pipe_str.find('|', start);
                const std::string tok = (bar == std::string::npos) ? pipe_str.substr(start) : pipe_str.substr(start, bar - start);
                if (!tok.empty() && std::find(pool.begin(), pool.end(), tok) == pool.end()) {
                    pool.push_back(tok);
                }
                if (bar == std::string::npos) break;
                start = bar + 1;
            }
        };
        push_pipe(cdef.sfx_emote);
        for (const auto& line : cdef.sfx_spawn_lines) {
            if (!line.empty() && std::find(pool.begin(), pool.end(), line) == pool.end()) {
                pool.push_back(line);
            }
        }
        if (pool.empty()) {
            push_pipe(cdef.sfx_ping);
        }
        if (pool.empty()) {
            return cdef.sfx_select.empty() ? "MenuPopup" : cdef.sfx_select;
        }
        const std::size_t idx = static_cast<std::size_t>(((slot % 8) + 8) % 8) % pool.size();
        return pool[idx];
    }

    static std::optional<CharacterDefinition> find_by_short_name(std::string query) {
        std::transform(query.begin(), query.end(), query.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (const auto& c : builtins()) {
            if (c.short_name == query) {
                return c;
            }
        }
        return std::nullopt;
    }

    static const CharacterDefinition& find_by_id(CharacterId id) {
        for (const auto& c : builtins()) {
            if (c.id == id) {
                return c;
            }
        }
        return builtins().front(); // Safe fallback to Raz
    }
};

} // namespace psycoop
