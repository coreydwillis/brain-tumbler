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
};

class CharacterRegistry {
public:
    static const std::vector<CharacterDefinition>& builtins() {
        static const std::vector<CharacterDefinition> kBuiltins = {
            {CharacterId::Raz,             "raz",          "Razputin Aquato",  "characters/dartnew.plb",             "",                                   "",                                    "",                                   "",                                  "",                                    "",                           true,  1.00f, 1.00f, 1.00f},
            {CharacterId::Lili,            "lili",         "Lili Zanotto",     "characters/lili.plb",                "",                                   "anims/lili/lili_waitcycle.jan",       "anims/bobby/run.jan",                "anims/bobby/jumpontorail.jan",      "anims/lili/punch.jan",                "",                           false, 0.45f, 0.95f, 0.55f},
            {CharacterId::Dogen,           "dogen",        "Dogen Boole",      "characters/dogen.plb",               "",                                   "anims/dogen/breathe_posea.jan",       "anims/dogen/runpanic.jan",           "anims/dogen/fall_loop.jan",         "anims/dogen/punch_priority.jan",      "",                           false, 0.78f, 0.55f, 1.00f},
            {CharacterId::SashaNein,       "sasha",        "Sasha Nein",       "characters/sasha.plb",               "",                                   "anims/sasha/sasha_idle1.jan",         "anims/bobby/run.jan",                "anims/bobby/jumpontorail.jan",      "anims/sasha/sashapsiblast.jan",       "",                           false, 0.45f, 0.72f, 1.00f},
            {CharacterId::MillaVodello,    "milla",        "Milla Vodello",    "characters/milla.plb",               "characters/milla_projection.plb",    "anims/milla/meditate.jan",            "anims/milla/milla_psi_move_loop.jan","anims/bobby/jumpontorail.jan",      "anims/milla/milla_psiblast.jan",      "",                           false, 1.00f, 0.48f, 0.82f},
            {CharacterId::FordCruller,     "ford",         "Ford Cruller",     "characters/janitor.plb",             "characters/janitorhintsystem.plb",   "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/bobby/jumpontorail.jan",      "anims/janitor/fordtk.jan",            "anims/janitor/hint_loop.jan",false, 0.40f, 0.90f, 0.85f},
            {CharacterId::CoachOleander,   "oleander",     "Coach Oleander",   "characters/coach.plb",               "characters/coach_projection.plb",    "anims/coach/coach_radioidle1.jan",    "anims/luchalibre/luchalibrerun.jan", "anims/luchalibre/tk_fall.jan",      "anims/coach/coachtk.jan",             "",                           false, 1.00f, 0.58f, 0.35f},
            {CharacterId::BoydCooper,      "boyd",         "Boyd Cooper",      "characters/boyd.plb",                "",                                   "anims/boyd/idle1.jan",                "anims/boyd/boydchalk_walk.jan",      "anims/bobby/jumpontorail.jan",      "anims/boyd/tk.jan",                   "",                           false, 0.88f, 0.94f, 1.00f},
            {CharacterId::StraitjacketRaz, "straitjacket", "Straitjacket Raz", "characters/dart_straightjacket.plb", "characters/bv_raz.plb",              "",                                    "",                                   "",                                  "",                                    "",                           true,  0.95f, 0.92f, 0.85f},
            {CharacterId::BobbyZilch,      "bobby",        "Bobby Zilch",      "characters/bobbyziltch.plb",         "",                                   "anims/bobby/talk_loop.jan",           "anims/bobby/run.jan",                "anims/bobby/jumpontorail.jan",      "anims/bobby/punch.jan",               "",                           false, 0.95f, 0.45f, 0.30f},
            {CharacterId::Censor,          "censor",       "Censor",           "characters/censorlevel1.plb",        "characters/bv_censorlevel1.plb",     "anims/censor1l/idle1.jan",            "anims/censor1l/run3.jan",            "anims/censor1l/jump_loop.jan",      "anims/censor1l/attackhopback.jan",    "",                           false, 0.65f, 0.68f, 0.78f},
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
