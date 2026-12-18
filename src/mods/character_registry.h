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
                "RazJumpVocals",
                "DoubleJumpBubble",
                "raz_melee_swipe|raz_melee_big_swing",
                "Find_PSI|GLRA030RA",
                "FS_Dirt_Land",
                "GLRA044RA|GLRA049RA|GLRA053RA",
                "GLRA055RA|GLRA056RA|GLAA004RA",
                "",
                {"GLAA004RA", "GLRA030RA", "GLRA035RA", "GLRA067RA", "GLRA075RA", "GLAG018RA", "GLGO055RA"}},
            {CharacterId::Lili,            "lili",         "Lili Zanotto",     "characters/lili.plb",                "",                                   "anims/lili/lili_waitcycle.jan",       "anims/lili/tk.jan",                  "anims/lili/lili_psireact.jan",      "anims/lili/punch.jan",                "",                           "anims/lili/flinch.jan",                "anims/lili/smellflower.jan",       "",                              false, 0.45f, 0.95f, 0.55f,
                "GLGO009LI",
                "ASLC001LI|ASLV004LI|CADE004LI|GLGO009LI",
                "ASCA073LI|ASLV017LI|DoubleJumpBubble",
                "ASLC002LI|ASBL002LI|ASAP009LI|CAHB000LI|tb_punch",
                "ASPR008LI|CALD002LI|PsiCard",
                "ASLC005LI|FS_Dirt_Land",
                "ASAP005LI|ASLC007LI|ASLC003LI|GLGO032LI",
                "GLGO009LI|ASLV017LI|CAGO000LI",
                "aslbvoice|asvoice|cavoice",
                {"CAGO000LI", "CAHB000LI", "CADE004LI", "ASCA073LI", "ASLV017LI", "GLGO009LI", "GLGO032LI", "GLGO053LI"}},
            {CharacterId::Dogen,           "dogen",        "Dogen Boole",      "characters/dogen.plb",               "",                                   "anims/dogen/idle1.jan",               "anims/dogen/runpanic.jan",           "anims/dogen/fall_loop.jan",         "anims/dogen/punch_priority.jan",      "anims/dogen/breathe_posea.jan", "anims/dogen/punchreaction.jan",      "anims/dogen/talk_hand_rt.jan",     "anims/dogen/fall_end.jan",      false, 0.78f, 0.55f, 1.00f,
                "GLGO003DO",
                "CAGW006DO|CAGW007DO|BBBI120DO|GLGO003DO",
                "CAHM004DO|CAGL008DO|DoubleJumpBubble",
                "CAGB003DO|CAGL000DO|CAGL011DO|BunnyPunch",
                "CAAD002DO|BBBI123DO|KidsBrain",
                "FS_Dirt_Land",
                "CAQZ004DO|BBQZ004DO|BBBI601DO|GLGO003DO",
                "BBBI123DO|CAAD002DO|GLGO003DO",
                "bbvoice|cagpvoice|cavoice",
                {"CAAD002DO", "BBBI112DO", "BBBI123DO", "BBBI120DO", "CAGB003DO", "GLGO003DO"}},
            {CharacterId::SashaNein,       "sasha",        "Sasha Nein",       "characters/sasha.plb",               "",                                   "anims/sasha/sasha_idle1.jan",         "anims/sasha/sashatk.jan",            "anims/sasha/jumpon_reaction.jan",   "anims/sasha/sashapsiblast.jan",       "",                           "anims/sasha/sasha_psiblast_reaction.jan","anims/sasha/sashagesture1.jan",  "",                              false, 0.45f, 0.72f, 1.00f,
                "GLGO020SA",
                "ASAP010SA|CAGH031SA|ASCA063SA|TargetJump",
                "ASCA063SA|CASE007SA|PsiCore",
                "ASAP011SA|SAFB011SA|ASCA043SA|SAFG001SA|PsiBlast",
                "SAFI007SA|CASE007SA|PsiCore",
                "FS_Dirt_Land",
                "CAQZ036SA|GLRE000SA|GLGO021SA",
                "CASE007SA|CAGH029SA|GLGO020SA",
                "aslbvoice|asvoice|savoice|cavoice",
                {"CAGH029SA", "CASE007SA", "ASCA063SA", "SAFB011SA", "GLGO020SA", "GLGO021SA", "GLRE000SA"}},
            {CharacterId::MillaVodello,    "milla",        "Milla Vodello",    "characters/milla.plb",               "characters/milla_projection.plb",    "anims/milla/meditate.jan",            "anims/milla/milla_psi_move_loop.jan","anims/milla/millatk.jan",           "anims/milla/milla_psiblast.jan",      "anims/milla/idle01.jan",     "anims/milla/milla_psiblast_reaction.jan","anims/milla/milla_danceloop01.jan","",                              false, 1.00f, 0.48f, 0.82f,
                "GLGO022MI",
                "ASAP018MI|MINO004MI|MINO003MI|GLGO022MI",
                "MINO011MI|MINO003MI|DoubleJumpBubble",
                "ASAP017MI|ASAP020MI|MINO001MI|MINO010MI|MeleePalmBomb",
                "MINO005MI|MINO014MI|PsiBubbleRoll",
                "MINO028MI|FS_Dirt_Land",
                "MINO031MI|ASAP019MI|ASCA007MI|GLGO023MI",
                "ASCA057MI|MINO011MI|MINO014MI|GLGO022MI",
                "mivoice|aslbvoice|asvoice",
                {"MINO001MI", "MINO011MI", "MINO014MI", "ASCA057MI", "MINO005MI", "GLGO022MI", "GLGO023MI"}},
            {CharacterId::FordCruller,     "ford",         "Ford Cruller",     "characters/janitor.plb",             "characters/janitorhintsystem.plb",   "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/pointup.jan",        "",                              false, 0.40f, 0.90f, 0.85f,
                "GLAD000FO",
                "ASBQ002FO|CAJI018FO|CAGA013FO|GLGO024FO|FordIn",
                "GLGO024FO|FordOut|FordIn",
                "GLAG003FO|GLAG004FO|CAKH000FO|CAJI021FO|MeleeFistImpact",
                "CAGA005FO|CAGA006FO|FordCall",
                "FS_Dirt_Land",
                "CAHJ000FO|CAHJ001FO|CAJI013FO|GLAD005FO",
                "GLAD000FO|CAJY017FO|GLGO024FO",
                "cavoice|asvoice",
                {"GLAD000FO", "GLAD004FO", "GLAG020FO", "GLGO024FO", "GLAF083FO", "CAJY017FO", "GLAD002FO"}},
            {CharacterId::CoachOleander,   "oleander",     "Coach Oleander",   "characters/coach.plb",               "characters/coach_projection.plb",    "anims/coach/coach_breathe.jan",       "anims/coach/coachtk.jan",            "anims/coach/coach_psiblast_reaction.jan","anims/coach/yourlatesoldier.jan","anims/coach/coach_radioidle1.jan","anims/coach/coach_psiblast_reaction.jan","anims/coach/yourlatesoldier.jan","",                              false, 1.00f, 0.58f, 0.35f,
                "GLGO025CO",
                "CAGT001CO|BBBI098CO|BBAC030CO|MeleeAir_Jump",
                "BBBI039CO|BBAC030CO|MeleeAir_Jump",
                "CALG005CO|CAMW016CO|BBAC029CO|BBAC031CO|MeatPunch",
                "BBBI036CO|BBBI039CO|AlertDefault",
                "MeatPlatformLand|FS_Dirt_Land",
                "CAGJ000CO|CAMX030CO|CAMX027CO|GLGO025CO",
                "BBAD036CO|ASCA072CO|BBBI036CO|GLGO025CO",
                "bbvoice|cakcvoice|asvoice",
                {"BBBI036CO", "BBAD036CO", "ASCA072CO", "CAMW016CO", "BBAC030CO", "GLGO025CO"}},
            {CharacterId::BoydCooper,      "boyd",         "Boyd Cooper",      "characters/boyd.plb",                "",                                   "anims/boyd/idle1.jan",                "anims/boyd/boydchalk_walk.jan",      "anims/boyd/tk.jan",                 "anims/boyd/firestarting.jan",         "",                           "anims/boyd/flinch.jan",                "anims/boyd/talk.jan",              "",                              false, 0.88f, 0.94f, 1.00f,
                "ASAY008BO",
                "ASAY015BO|ASBR192BO|ASBR188BO|FireBlast",
                "ASBR189BO|ASAY015BO|FireBlast",
                "ASBR185BO|ASBR126BO|FireBlast",
                "ASBR121BO|ASAY008BO|Clairvoyance",
                "FS_Dirt_Land",
                "ASBR127BO|ASBR193BO|ASBR190BO|FirestartingDetonate",
                "ASAY008BO|ASBR123BO|ASBR188BO",
                "mmvoice|asvoice|asgrvoice",
                {"ASAY008BO", "ASAY015BO", "ASBR121BO", "ASBR185BO", "ASBR123BO", "FireBlast"}},
            {CharacterId::StraitjacketRaz, "straitjacket", "Straitjacket Raz", "characters/dart_straightjacket.plb", "characters/bv_raz.plb",              "",                                    "",                                   "",                                  "",                                    "",                           "",                                     "",                                 "",                              true,  0.95f, 0.92f, 0.85f,
                "GLAY005RA",
                "RazJumpVocals",
                "DoubleJumpBubble",
                "raz_melee_big_swing|raz_melee_swipe",
                "Clairvoyance|GLAY005RA",
                "FS_Dirt_Land",
                "GLRA048RA|GLRA052RA|GLRA044RA",
                "GLRA052RA|GLRA048RA|GLAY005RA",
                "",
                {"GLAY005RA", "GLAN003RA", "GLRA079RA", "GLRA048RA", "GLRA063RA", "GLRA064RA"}},
            {CharacterId::BobbyZilch,      "bobby",        "Bobby Zilch",      "characters/bobbyziltch.plb",         "",                                   "anims/bobby/b_breathe.jan",           "anims/bobby/run.jan",                "anims/bobby/jumpontorail.jan",      "anims/bobby/punch.jan",               "anims/bobby/talk_loop.jan",  "anims/bobby/flinch.jan",               "anims/bobby/a_taunt01.jan",        "",                              false, 0.95f, 0.45f, 0.30f,
                "GLGO015BZ",
                "MIAC001BZ|CAHE021BZ|CAHE000BZ|TightropeJump",
                "CAEM003BZ|MIAC002BZ|TightropeJump",
                "CADN000BZ|CACQ005BZ|BBAP002BZ|CANC002BZ|BunnyPunch",
                "CAFO001BZ|CADN000BZ|ConfusionGrenadeThrow",
                "FS_Dirt_Land",
                "GLGO015BZ|CAEE000BZ|CACQ012BZ",
                "BBBK200BZ|BBAP004BZ|CAEM003BZ|GLGO015BZ",
                "cabhvoice|bbvoice|mivoice",
                {"BBBK200BZ", "CAEM003BZ", "CAHE021BZ", "BBAP002BZ", "GLGO015BZ"}},
            {CharacterId::Censor,          "censor",       "Censor",           "characters/censorlevel1.plb",        "characters/bv_censorlevel1.plb",     "anims/censor1l/idle1.jan",            "anims/censor1l/run3.jan",            "anims/censor1l/jump_loop.jan",      "anims/censor1l/melee1_scaled.jan",    "",                           "anims/censor1l/damagefront_med.jan",   "anims/censor1l/scold.jan",         "anims/censor1l/jump_end.jan",   false, 0.65f, 0.68f, 0.78f,
                "CensorAlert",
                "CensorJumpUp|CensorMinionJumpUp|BurlyCensorJumpUp",
                "CensorPortalSwoosh|CensorGeronimo|CensorJumpUp",
                "CensorAttack|CensorWindup|CensorSonicAttack|CensorHit",
                "CensorAlert|CensorScream",
                "CensorFS_Land|BurlyCensorFS_Land",
                "Censor1L_Damage|Censor2L_Damage|CensorMinionDamage|CensorLifted",
                "censor_no1|censor_no2|censor_no3|CensorPatrol",
                "",
                {"CensorAlert", "CensorSpawn", "CensorPatrol", "censor_no1", "censor_no2", "censor_no3", "CensorScream"}},
        };
        return kBuiltins;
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
