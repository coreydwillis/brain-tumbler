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
    bool uses_raz_rig = false;       // True only if skeleton matches DartNew (hatRoot_1 / PackRootJ_1)
    float tint_r = 1.0f;             // Fallback SetEntityColor tint when NPC .plb isn't available
    float tint_g = 1.0f;
    float tint_b = 1.0f;
    std::string sfx_select;          // Primary verified CommonVoice/CommonFX cue (fallback)
    std::string sfx_jump;            // Verified CommonFX character jump cue (always sounds like a jump!)
    std::string sfx_attack;          // Verified CommonFX character melee attack cue (always sounds like an attack!)
    std::string sfx_ping;            // Verified CommonFX character waypoint ping cue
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
            {CharacterId::Raz,             "raz",          "Razputin Aquato",  "characters/dartnew.plb",             "",                                   "",                                    "",                                   "",                                  "",                                    "",                           true,  1.00f, 1.00f, 1.00f, "GLAA004RA",  "RazJumpVocals",         "raz_melee_swipe",     "Find_PSI",
                {"GLAA004RA", "GLRA030RA", "GLRA035RA", "GLRA067RA", "GLRA075RA", "GLAG018RA", "GLGO055RA"}},
            {CharacterId::Lili,            "lili",         "Lili Zanotto",     "characters/lili.plb",                "",                                   "anims/lili/lili_waitcycle.jan",       "anims/lili/tk.jan",                  "anims/lili/flinch.jan",             "anims/lili/punch.jan",                "",                           false, 0.45f, 0.95f, 0.55f, "GLGO009LI",  "DoubleJumpBubble",      "tb_punch",            "PsiCard",
                {"CAGO000LI", "CAHB000LI", "CABC003LI", "CADE004LI", "ASAP002LI", "GLGO009LI", "GLGO032LI", "GLGO053LI"}},
            {CharacterId::Dogen,           "dogen",        "Dogen Boole",      "characters/dogen.plb",               "",                                   "anims/dogen/breathe_posea.jan",       "anims/dogen/runpanic.jan",           "anims/dogen/fall_loop.jan",         "anims/dogen/punch_priority.jan",      "",                           false, 0.78f, 0.55f, 1.00f, "GLGO003DO",  "jump",                  "BunnyPunch",          "KidsBrain",
                {"CAAD002DO", "CAAD005DO", "CAAD009DO", "CAAD011DO", "CAAD015DO", "GLGO003DO"}},
            {CharacterId::SashaNein,       "sasha",        "Sasha Nein",       "characters/sasha.plb",               "",                                   "anims/sasha/sasha_idle1.jan",         "anims/sasha/sashatk.jan",            "anims/sasha/jumpon_reaction.jan",   "anims/sasha/sashapsiblast.jan",       "",                           false, 0.45f, 0.72f, 1.00f, "GLGO020SA",  "TargetJump",            "PsiBlast",            "PsiCore",
                {"CAGH029SA", "CAGH027SA", "CAGC020SA", "CAGD020SA", "SAAG013SA", "GLGO020SA", "GLGO021SA", "GLRE000SA"}},
            {CharacterId::MillaVodello,    "milla",        "Milla Vodello",    "characters/milla.plb",               "characters/milla_projection.plb",    "anims/milla/meditate.jan",            "anims/milla/milla_psi_move_loop.jan","anims/milla/millatk.jan",           "anims/milla/milla_psiblast.jan",      "anims/milla/idle01.jan",     false, 1.00f, 0.48f, 0.82f, "GLGO022MI",  "DoubleJumpBubble",      "MeleePalmBomb",       "PsiBubbleRoll",
                {"CAEC002MI", "CAEH001MI", "CAEG000MI", "CAHT001MI", "MIAA002MI", "MIAA007MI", "GLGO022MI", "GLGO023MI"}},
            {CharacterId::FordCruller,     "ford",         "Ford Cruller",     "characters/janitor.plb",             "characters/janitorhintsystem.plb",   "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/jumpon_reaction.jan", "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan",false, 0.40f, 0.90f, 0.85f, "GLAD000FO",  "FordIn",                "MeleeFistImpact",     "FordCall",
                {"GLAD000FO", "GLAD004FO", "GLAG020FO", "GLGO024FO", "GLAF083FO", "GLAC000FO", "GLAD002FO"}},
            {CharacterId::CoachOleander,   "oleander",     "Coach Oleander",   "characters/coach.plb",               "characters/coach_projection.plb",    "anims/coach/coach_radioidle1.jan",    "anims/coach/coachtk.jan",            "anims/coach/coach_psiblast_reaction.jan","anims/coach/yourlatesoldier.jan","",                           false, 1.00f, 0.58f, 0.35f, "GLGO025CO",  "MeleeAir_Jump",         "MeatPunch",           "AlertDefault",
                {"CAGB022CO", "CAGT000CO", "CACS004CO", "BBAB015CO", "BBAB017CO", "GLGO025CO"}},
            {CharacterId::BoydCooper,      "boyd",         "Boyd Cooper",      "characters/boyd.plb",                "",                                   "anims/boyd/idle1.jan",                "anims/boyd/boydchalk_walk.jan",      "anims/boyd/tk.jan",                 "anims/boyd/firestarting.jan",         "",                           false, 0.88f, 0.94f, 1.00f, "FireBlast",  "jump",                  "FireBlast",           "Clairvoyance",
                {"ASAY008BO", "ASAY003BO", "ASAY004BO", "ASAY013BO", "ASBR001BO", "ASBR002BO", "FireBlast"}},
            {CharacterId::StraitjacketRaz, "straitjacket", "Straitjacket Raz", "characters/dart_straightjacket.plb", "characters/bv_raz.plb",              "",                                    "",                                   "",                                  "",                                    "",                           true,  0.95f, 0.92f, 0.85f, "GLAY005RA",  "RazJumpVocals",         "raz_melee_big_swing", "Clairvoyance",
                {"GLAY005RA", "GLAN003RA", "GLRA079RA", "GLRA048RA", "GLRA063RA", "GLRA064RA"}},
            {CharacterId::BobbyZilch,      "bobby",        "Bobby Zilch",      "characters/bobbyziltch.plb",         "",                                   "anims/bobby/talk_loop.jan",           "anims/bobby/run.jan",                "anims/bobby/jumpontorail.jan",      "anims/bobby/punch.jan",               "",                           false, 0.95f, 0.45f, 0.30f, "GLGO015BZ",  "TightropeJump",         "raz_melee_hit",       "ConfusionGrenadeThrow",
                {"CAAS020BZ", "CACQ005BZ", "CACQ015BZ", "CABI033BZ", "GLGO015BZ"}},
            {CharacterId::Censor,          "censor",       "Censor",           "characters/censorlevel1.plb",        "characters/bv_censorlevel1.plb",     "anims/censor1l/idle1.jan",            "anims/censor1l/run3.jan",            "anims/censor1l/jump_loop.jan",      "anims/censor1l/melee1_scaled.jan",    "",                           false, 0.65f, 0.68f, 0.78f, "CensorAlert","CensorJumpUp",          "CensorAttack",        "CensorScream",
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
