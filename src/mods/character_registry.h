#pragma once

#include "mods/emote_tables.h"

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
    float visual_scale = 1.0f;   // Drawn size only, not physics. Keeps the model under about 300 units tall and 340 wide; Raz is 123.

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

// The groups Choose a Character lists everyone in
enum class CharacterGroup { Campers, GrownUps, Minds, Creatures };

class CharacterRegistry {
public:
    static const char* group_name(CharacterGroup g) {
        static constexpr const char* kNames[] = {"CAMPERS", "COUNSELORS AND ASYLUM", "MENTAL WORLDS", "CREATURES"};
        return kNames[static_cast<std::size_t>(g)];
    }
    static CharacterGroup group_of(CharacterId id) {
        using C = CharacterId;
        switch (id) {
        case C::Raz: case C::Lili: case C::Dogen: case C::BobbyZilch: case C::StraitjacketRaz: case C::Chloe: case C::Benny:
        case C::Maloof: case C::Mikhail: case C::Phoebe: case C::Quentin: case C::Vernon: case C::Crystal: case C::Elton:
        case C::Nils: case C::JT: case C::Kitty: case C::Franke: case C::Clem: case C::Milka: case C::Chops: case C::Elka:
            return CharacterGroup::Campers;
        case C::SashaNein: case C::MillaVodello: case C::FordCruller: case C::CoachOleander: case C::BoydCooper:
        case C::Sheegor: case C::DrLoboto: case C::Gloria: case C::FredBonaparte: case C::CasualFred: case C::NinjaFord:
        case C::ChefFord: case C::ScoutmasterFord: case C::AdmiralFord: case C::Edgar: case C::Crispin:
            return CharacterGroup::GrownUps;
        case C::CampBear: case C::CampCougar: case C::CampSquirrel: case C::CampSalamander: case C::Linda: case C::ElOdio:
        case C::BulldogPainter: case C::ColliePainter: case C::DalmatianPainter: case C::StBernardPainter: case C::Pokeylope:
        case C::DemonBunny: case C::Hellhound: case C::Thistle: case C::HappyFlower: case C::HappyPuppy: case C::Harpy:
        case C::HappyBird: case C::BucketOfSnails: case C::Nightmare: case C::AsylumRat: case C::CircusRabbit:
        case C::Seagull: case C::AsylumCrow:
            return CharacterGroup::Creatures;
        default:
            return CharacterGroup::Minds;
        }
    }
    // One line about a character, in our own words. Up to 52 letters fit beside the character on a small screen.
    static const char* about(CharacterId id) {
        using C = CharacterId;
        switch (id) {
        case C::Raz: return "Ran away from the circus to become a Psychonaut.";
        case C::Lili: return "Talks to plants, and is bored with camp.";
        case C::Dogen: return "Wears a foil hat so that nobody's head explodes.";
        case C::SashaNein: return "Calm, careful and always running an experiment.";
        case C::MillaVodello: return "Teaches levitation, and never misses a party.";
        case C::FordCruller: return "Camp janitor, cook, admiral and ranger in one.";
        case C::CoachOleander: return "Runs Basic Braining like a boot camp.";
        case C::BoydCooper: return "Asylum guard, and sure that it's all connected.";
        case C::StraitjacketRaz: return "Raz, dressed as an asylum patient.";
        case C::BobbyZilch: return "Camp bully with the tallest hair around.";
        case C::Censor: return "Stamps NO on thoughts that don't belong.";
        case C::Sheegor: return "Dr. Loboto's helper, and Mr. Pokeylope's friend.";
        case C::DrLoboto: return "A dentist who pulls brains instead of teeth.";
        case C::GMan: return "A man in a trench coat, and a terrible actor.";
        case C::Gloria: return "A stage star waiting for her next great role.";
        case C::FredBonaparte: return "Lost a board game to a patient, again and again.";
        case C::Chloe: return "Waits for a ride home, from another planet.";
        case C::Benny: return "Bobby's sidekick, never far behind him.";
        case C::Maloof: return "Small, and tired of being picked on.";
        case C::Mikhail: return "Strong, quiet, and hunting the hairless bear.";
        case C::Phoebe: return "Drummer who starts fires when she's angry.";
        case C::Quentin: return "Laid-back musician in a band with Phoebe.";
        case C::Vernon: return "Has a story to tell. A very long one.";
        case C::Matador: return "Proud bullfighter of Black Velvetopia.";
        case C::Napoleon: return "The emperor in Fred's head, and a sore winner.";
        case C::VelvetopiaRaz: return "Raz, painted on black velvet.";
        case C::NinjaFord: return "Ford in a ninja suit. You didn't see him.";
        case C::ChefFord: return "Ford in the camp kitchen. Don't ask what's cooking.";
        case C::YoungOleander: return "The Coach as a boy, from his own memories.";
        case C::ElCobra: return "Masked wrestler who strikes like a snake.";
        case C::Butcher: return "A giant with a cleaver, from the Meat Circus.";
        case C::CasualFred: return "Fred on his day off. Never used in the game.";
        case C::Crystal: return "Cheers with Clem, always with a smile.";
        case C::Elton: return "Would rather be out on the lake with the fish.";
        case C::Nils: return "Thinks he's a ladies' man. Nobody else does.";
        case C::JT: return "A cowboy, a long way from the ranch.";
        case C::Kitty: return "Popular, and happy to tell you so.";
        case C::Franke: return "Kitty's best friend, and first to agree with her.";
        case C::Clem: return "Cheers with Crystal, at full volume.";
        case C::ScoutmasterFord: return "Ford in uniform, ready for the next hike.";
        case C::AdmiralFord: return "Ford runs the boathouse, so he's an admiral.";
        case C::ElTiger: return "Masked wrestler who pounces like a tiger.";
        case C::ElDragon: return "Masked wrestler with a fiery temper.";
        case C::ElEagle: return "Masked wrestler who attacks from above.";
        case C::Edgar: return "Paints bullfights, all on black velvet.";
        case C::Crispin: return "Keeps the asylum's elevator to himself.";
        case C::Becky: return "Stagehand who keeps Gloria's show running.";
        case C::Jasper: return "Theater critic who never liked a single play.";
        case C::Phantom: return "Haunts the theater, and ruins every show.";
        case C::DenMother: return "Leads the Rainbow Squirts, and guards a secret.";
        case C::RainbowSquirt: return "Sells cookies. Definitely not a spy.";
        case C::Kochamara: return "Hero who shouts the name of every attack.";
        case C::KnifeThrower: return "Circus act with a very good aim.";
        case C::EvilAugustus: return "Raz's father, the way Raz fears him.";
        case C::DemonBunny: return "A bunny that stayed in the Meat Circus too long.";
        case C::BurlyCensor: return "A Censor that works out.";
        case C::BulldogPainter: return "One of Black Velvetopia's painting dogs.";
        case C::HeartyKnight: return "A brave game piece from Waterloo.";
        case C::Milka: return "Turns invisible, and sees more than she says.";
        case C::Chops: return "J.T.'s best friend at camp.";
        case C::Elka: return "Sees the future, mostly her own love life.";
        case C::CampBear: return "Has psychic claws, and doesn't hug.";
        case C::CampCougar: return "Starts fires by staring. Don't pet it.";
        case C::ElOdio: return "The giant bull that charges through Velvetopia.";
        case C::Linda: return "The lake monster, once you get to know her.";
        case C::MegaCensor: return "The biggest Censor, for the biggest NO.";
        case C::CampSquirrel: return "Small, quick and bad at sharing.";
        case C::CampSalamander: return "Small, damp and quick to hide.";
        case C::ColliePainter: return "A painting dog with a lot of hair to keep clean.";
        case C::DalmatianPainter: return "A painting dog. The spots aren't paint.";
        case C::StBernardPainter: return "A painting dog with a very warm coat.";
        case C::Lampita: return "Flamenco dancer with an arena full of admirers.";
        case C::BigCensor: return "A Censor with a longer reach.";
        case C::BombCensor: return "A Censor that says NO by blowing up.";
        case C::Pokeylope: return "A turtle, and the wisest one in the asylum.";
        case C::Milkman: return "His milk is delicious.";
        case C::PigtailDancer: return "Party guest in Milla's mind. Never sits down.";
        case C::AfroDancer: return "Party guest in Milla's mind, with the best hair.";
        case C::ConeDancer: return "Party guest who wore the hat for the occasion.";
        case C::TopHatDancer: return "Party guest, dressed up for the dance floor.";
        case C::LungfishZealot: return "True believer in Lungfishopolis.";
        case C::LungfishOfficer: return "Police in a city that a giant keeps stepping on.";
        case C::LungfishLady: return "Lives in Lungfishopolis, and runs from giants.";
        case C::LungfishGent: return "Well-dressed citizen of Lungfishopolis.";
        case C::Hellhound: return "A guard dog from a bad dream.";
        case C::Thistle: return "All prickles. Handle with care.";
        case C::HappyFlower: return "Always in bloom, always smiling.";
        case C::HappyPuppy: return "Happy to see you. Happy to see everyone.";
        case C::Harpy: return "Half bird, all bad temper.";
        case C::HappyBird: return "Sings whether you asked or not.";
        case C::BucketOfSnails: return "A bucket. The snails do the walking.";
        case C::Carpenter: return "Game piece who builds for whoever asks nicely.";
        case C::PeasantMilitia: return "Game piece who would rather be farming.";
        case C::WaterlooSoldier: return "Game piece, always ready to march.";
        case C::WalkingCannon: return "Game piece on legs. Stand to one side.";
        case C::Nightmare: return "A bad memory that learned to walk.";
        case C::AsylumRat: return "Bursts into a cloud that leaves you confused.";
        case C::CircusRabbit: return "Hops around the Meat Circus as if all is well.";
        case C::Seagull: return "Wants your lunch.";
        case C::AsylumCrow: return "Watches the asylum, and complains about it.";
        default: return "";
        }
    }
    // Every character by group, as positions in builtins()
    static const std::vector<std::size_t>& by_group() {
        static const std::vector<std::size_t> order = [] {
            std::vector<std::size_t> out(builtins().size());
            for (std::size_t i = 0; i < out.size(); ++i) out[i] = i;
            std::stable_sort(out.begin(), out.end(), [](std::size_t a, std::size_t b) {
                return group_of(builtins()[a].id) < group_of(builtins()[b].id);
            });
            return out;
        }();
        return order;
    }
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
            {CharacterId::Dogen,           "dogen",        "Dogen Boole",      "characters/dogen.plb",               "",                                   "anims/dogen/idle1.jan",               "anims/dogen/runpanic.jan",           "anims/dogen/fall_loop.jan",         "anims/dogen/psycoop_punch.jan",      "anims/dogen/breathe_posea.jan", "anims/dogen/punchreaction.jan",      "anims/dogen/talk_hand_rt.jan",     "anims/dogen/fall_end.jan",      false, 0.78f, 0.55f, 1.00f,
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
            {CharacterId::FordCruller,     "ford",         "Ford Cruller",     "characters/janitor.plb",             "characters/janitorhintsystem.plb",   "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/a_viola_scout.jan",        "",                              false, 0.40f, 0.90f, 0.85f,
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
                {"ASAI000LO", "ASAI001LO", "ASAI002LO", "ASAI003LO", "ASAI004LO"}, 0.85f},
            {CharacterId::GMan,            "gman",         "G-Man",            "characters/gman.plb",                "",                                   "anims/gman/arrestsequence_idle.jan",  "anims/gman/walk.jan",                "anims/gman/tk_loop.jan",    "anims/gman/rollingpinhit.jan",            "anims/gman/riflescan_loop.jan", "anims/gman/gman_diebackflip.jan", "anims/gman/keypad.jan",         "",                              false, 0.52f, 0.62f, 0.72f,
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
                {"ASAX002GL", "ASAX004GL", "ASAX005GL", "ASAX006GL", "ASAX007GL"}, 0.85f},
            {CharacterId::FredBonaparte,   "fred",         "Fred Bonaparte",   "characters/fredbonaparte.plb",       "",                                   "anims/fred_bonaparte/bona_idle.jan","anims/fred_bonaparte/fred_run.jan","anims/fred_bonaparte/fred_shout_orders.jan","anims/fred_bonaparte/fred_drop_piecea.jan","anims/fred_bonaparte/fred_stand_b.jan","anims/fred_bonaparte/fred_talkmeek.jan","anims/fred_bonaparte/bona_beingfrench.jan","",                           false, 0.36f, 0.56f, 0.94f,
                "ASAS001FR",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|PsiBlast",
                "ASAS001FR|ASAS002FR|ASAS004FR",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "ASAS001FR|ASAS002FR|ASAS004FR|ASAS008FR",
                "ascovoice|wwvoice",
                {"ASAS001FR", "ASAS002FR", "ASAS004FR", "ASAS008FR", "ASAT000FR", "WWAB000FR"}, 0.78f},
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
                {"BVAG000MA", "BVAG004MA", "BVAG005MA", "BVAG006MA", "BVAG007MA"}, 0.75f},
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
                {"WWAB007NP", "WWAB011NP", "WWAB012NP", "WWAB013NP", "WWAC000NP"}, 0.45f},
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
            {CharacterId::NinjaFord,       "ninjaford",    "Ninja Ford",        "characters/janitorninja.plb",       "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/a_viola_scout.jan",        "",                              false, 0.22f, 0.86f, 0.72f,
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
            {CharacterId::ChefFord,        "chefford",     "Chef Ford",         "characters/janitorcook.plb",        "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/a_viola_scout.jan",        "",                              false, 0.96f, 0.94f, 0.86f,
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
            {CharacterId::ElCobra,         "cobra",        "El Cobra (Luchador)","characters/luchalibre_cobra.plb",  "characters/matador.plb",             "anims/luchalibre/cobraidle1.jan",     "anims/luchalibre/cobrawalk.jan",     "anims/luchalibre/armsraised.jan","anims/luchalibre/cobramelee1.jan", "anims/luchalibre/cobraidle1.jan","anims/luchalibre/luchalibretakedamage.jan","anims/luchalibre/victory_loop.jan","",                      false, 0.24f, 0.88f, 0.42f,
                "BVAE000CB",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVAE000CB|BVAE001CB|BVAE002CB",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVAE000CB|BVAE001CB|BVAE002CB|BVAE003CB",
                "bvvoice",
                {"BVAE000CB", "BVAE001CB", "BVAE002CB", "BVAE003CB", "BVAE004CB", "BVAE005CB"}, 0.600f},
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
                {"MCAE000BU", "MCAE001BU", "MCAE002BU", "MCAE003BU", "MCAE004BU", "MCAE005BU"}, 0.58f},
            {CharacterId::CasualFred,      "fredtshirt",   "Casual Fred (Unused)","characters/fredbonaparte_tshirt.plb","characters/fredbonaparte.plb",    "anims/fred_bonaparte/fred_idle.jan","anims/fred_bonaparte/fred_run.jan","anims/fred_bonaparte/fred_shout_orders.jan","anims/fred_bonaparte/fred_drop_piecea.jan","anims/fred_bonaparte/fred_lookingaround.jan","anims/fred_bonaparte/fred_talkmeek.jan","anims/fred_bonaparte/fred_talkconfident.jan","",                   false, 0.72f, 0.84f, 0.96f,
                "WWAB000FR",
                "TargetJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "WWAB000FR|WWAB001FR|WWAB002FR",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "WWAB000FR|WWAB001FR|WWAB002FR|WWAB003FR",
                "wwvoice|ascovoice",
                {"WWAB000FR", "WWAB001FR", "WWAB002FR", "WWAB003FR", "WWAB004FR", "ASAS001FR"}, 0.78f},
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
                "CAAQ005EF",
                "TightropeJump",
                "DoubleJumpBubble",
                "MeleeFistImpact|tb_punch",
                "CAAQ010EF|CAAQ005EF",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "CAAQ005EF|CAAQ002EF|CABH020EF",
                "cabhvoice|cakcvoice",
                {"CAAQ005EF", "CAAQ002EF", "CAAQ010EF", "CAQT001EF"}},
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
            {CharacterId::ScoutmasterFord, "scoutford",    "Scoutmaster Ford",  "characters/janitorscoutmaster.plb", "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_scout.jan",       "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/a_viola_scout.jan",        "",                              false, 0.62f, 0.84f, 0.44f,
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
            {CharacterId::AdmiralFord,     "skipperford",  "Admiral Ford",      "characters/janitorskipper.plb",     "characters/janitor.plb",             "anims/janitor/idle1_janitor.jan",     "anims/janitor/walk_janitor.jan",     "anims/janitor/fordtk.jan",          "anims/janitor/ninja_slap.jan",        "anims/janitor/hint_loop.jan","anims/janitor/jumpon_reaction.jan",    "anims/janitor/a_viola_scout.jan",        "",                              false, 0.28f, 0.64f, 0.96f,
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
            {CharacterId::ElTiger,         "tiger",        "El Tiger (Luchador)","characters/luchalibre_tiger.plb",  "characters/matador.plb",             "anims/luchalibre/luchalibretigerstance.jan","anims/luchalibre/tigerwalk.jan","anims/luchalibre/tigerattack1_start.jan","anims/luchalibre/tigercrouch_swipe.jan","anims/luchalibre/tigercrouch.jan","anims/luchalibre/luchalibretakedamage.jan","anims/luchalibre/armsraised.jan",  "",                              false, 0.98f, 0.62f, 0.18f,
                "BVTI000TI",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVTI000TI|BVTI001TI|BVTI002TI",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVTI000TI|BVTI001TI|BVTI002TI|BVTR000TI",
                "bvvoice",
                {"BVTI000TI", "BVTI001TI", "BVTI002TI", "BVTI003TI", "BVTI007TI", "BVTR000TI"}, 0.637f},
            {CharacterId::ElDragon,        "dragon",       "El Dragon (Luchador)","characters/luchalibre_dragon.plb","characters/matador.plb",             "anims/luchalibre/dragonidle1.jan",    "anims/luchalibre/dragonwalk.jan",    "anims/luchalibre/dragonattack_start.jan","anims/luchalibre/dragonmelee1.jan","anims/luchalibre/luchalibredragonstance.jan","anims/luchalibre/luchalibretakedamage.jan","anims/luchalibre/berserker.jan",   "",                              false, 0.96f, 0.28f, 0.28f,
                "BVAC002DR",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVAC002DR|BVDI000DR|BVDI001DR",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVAC002DR|BVDI000DR|BVDI001DR|BVDI002DR",
                "bvvoice",
                {"BVAC002DR", "BVAC007DR", "BVDI000DR", "BVDI001DR", "BVDI002DR", "BVWU003DR"}, 0.525f},
            {CharacterId::ElEagle,         "eagle",        "El Eagle (Luchador)","characters/luchalibre_eagle.plb", "characters/matador.plb",             "anims/luchalibre/eagleidle1.jan",     "anims/luchalibre/eaglewalk.jan",     "anims/luchalibre/eagleattack1_start.jan","anims/luchalibre/eaglemelee1.jan","anims/luchalibre/eagleidle1.jan","anims/luchalibre/luchalibretakedamage.jan",  "anims/luchalibre/armsraised.jan",  "",                              false, 0.96f, 0.86f, 0.28f,
                "BVEI000EA",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "BVEI000EA|BVEI001EA|BVWU006EA",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "BVEI000EA|BVEI001EA|BVWU006EA",
                "bvvoice",
                {"BVEI000EA", "BVEI001EA", "BVWU006EA"}, 0.435f},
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
                {"ASAW000ED", "ASAW001ED", "ASAW002ED", "ASAW003ED", "ASAW004ED", "ASAW005ED"}, 0.562f},
            {CharacterId::Crispin,         "crispin",      "Crispin Whytehead", "characters/crispenwhitehead.plb",   "",                                   "anims/orderly/ord_pose.jan",         "anims/orderly/ord_run.jan",          "anims/orderly/psycoop_jump.jan",   "anims/orderly/ord_kick_game.jan",     "anims/orderly/ord_walk.jan",   "anims/orderly/crispin_psiblast_reaction.jan","anims/orderly/ord_taunt.jan",       "",                              false, 0.82f, 0.90f, 0.96f,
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
            {CharacterId::Jasper,          "jasper",       "Jasper Rolls (Critic)","characters/jasper.plb",            "",                                   "anims/jasper/breathidle.jan",        "anims/jasper/flyidle.jan",           "anims/jasper/falling.jan",          "anims/jasper/shoot.jan",              "anims/jasper/breathidle_2.jan","anims/jasper/confusion.jan",              "anims/jasper/talk_angry.jan",       "anims/jasper/impact.jan",       false, 0.90f, 0.64f, 0.36f,
                "THAA010JA",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "THAA010JA|THAA013JA|THBF007JA",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "THAA010JA|THAA013JA|THBF007JA|THBF008JA",
                "thvoice",
                {"THAA010JA", "THAA013JA", "THBF007JA", "THBF008JA", "THBF009JA", "THBF010JA"}, 0.210f},
            {CharacterId::Phantom,         "phantom",      "The Phantom",       "characters/phantom.plb",            "",                                   "anims/phantom/phantom_breathe.jan",  "anims/phantom/psycoop_walk.jan",     "anims/phantom/blocklight_loop.jan", "anims/phantom/phantomattack.jan",     "anims/phantom/phantom_breathe.jan","anims/phantom/deflect.jan",        "anims/phantom/blocklight_start.jan",       "",                              false, 0.62f, 0.28f, 0.78f,
                "THBN000PT",
                "TargetJump",
                "DoubleJumpBubble",
                "PsiBlast|MeleeFistImpact",
                "THBN000PT|THBN001PT|THBN002PT",
                "FS_Dirt_Land",
                "MeleeFistImpact",
                "THBN000PT|THBN001PT|THBN002PT|THBN003PT",
                "thvoice",
                {"THBN000PT", "THBN001PT", "THBN002PT", "THBN003PT", "THBN004PT", "THBN005PT"}, 0.637f},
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
                {"MMAP000DM", "MMAP001DM", "MMAP002DM", "MMAP003DM", "MMAP004DM", "MMAP005DM"}, 0.70f},
            {CharacterId::RainbowSquirt,   "squirt",       "Rainbow Squirt",    "characters/rainbowsquirt.plb",      "",                                   "anims/rainbow_squirts/idle1.jan",    "anims/rainbow_squirts/walk.jan",     "anims/rainbow_squirts/jumpfromwindow.jan","anims/rainbow_squirts/knock.jan","anims/rainbow_squirts/idle2.jan","anims/rainbow_squirts/psireaction_combined.jan","anims/rainbow_squirts/whisper.jan","",                         false, 0.34f, 0.86f, 0.52f,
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
            {CharacterId::Kochamara,       "kochamara",    "Kochamara (Ultra Coach)","characters/ultracoach.plb",    "characters/coach.plb",               "anims/ultracoach/ultracoachbreathe.jan","anims/ultracoach/ultracoachshufflefwd.jan","anims/ultracoach/ultracoachflycycle.jan","anims/ultracoach/ultracoachkick.jan","anims/ultracoach/kungfuposea.jan","anims/ultracoach/ultracoachdamaged.jan","anims/ultracoach/kungfuposec_idle.jan","",                         false, 0.98f, 0.32f, 0.22f,
                "LOAA001CO",
                "MeleeAir_Jump",
                "DoubleJumpBubble",
                "MeatPunch|MeleePalmBomb",
                "LOAA001CO|LOAA002CO|LOAA003CO",
                "MeleeAir_LandBoom|FS_Dirt_Land",
                "MeleeFistImpact",
                "LOAA001CO|LOAA002CO|LOAD001CO|LOAD002CO",
                "lovoice",
                {"LOAA001CO", "LOAA002CO", "LOAA003CO", "LOAA004CO", "LOAD001CO", "LOAD002CO"}, 1.00f},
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
                {"MCAE000BU", "MCAE001BU", "MCAE002BU", "MCAE003BU"}, 0.540f},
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
                {"CAMM005EV", "MCAJ006EV", "MCAJ007EV", "MCAJ009EV"}, 0.68f},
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
                {"censor_no4", "censor_no1", "censor_no2", "censor_no3", "CensorSpawn", "CensorPatrol"}, 1.00f},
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
                {"BVAM000BD", "BVAM001BD", "BVAM002BD", "BVBI000BD", "BVBI001BD", "BVBI002BD"}, 0.540f},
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
                {"WWAJ001KN", "WWAJ004KN", "WWAJ006KN", "WWAQ001KN", "WWAQ002KN", "WWAQ003KN"}, 0.75f},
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
            {CharacterId::Elka, "elka", "Elka Doom", "characters/elka.plb", "",
                "anims/campkids/idle01.jan", "anims/campkids/run01.jan", "anims/campkids/jumpjoy01.jan", "anims/campkids/elka_comehere.jan",
                "anims/campkids/breathe.jan", "anims/campkids/cower01.jan", "anims/campkids/elka_comehere.jan", "",
                false, 0.71f, 0.55f, 0.88f,
                "CAII001EL", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "CAII001EL|CAHV001EL", "FS_Dirt_Land", "MeleeFistImpact", "MIAB005EL|CAII001EL|CAJQ005EL", "camavoice|cavoice|mivoice|cakcvoice", {"CAHV001EL", "CAII001EL", "MIAB005EL", "CAJQ005EL"}, 1.00f},
            {CharacterId::CampBear, "bear", "Camp Bear", "characters/bear.plb", "",
                "anims/bear/idle.jan", "anims/bear/run.jan", "anims/bear/jump_loop.jan", "anims/bear/meleeattack1.jan",
                "", "anims/bear/flinch.jan", "anims/bear/swipeup.jan", "anims/bear/jump_end.jan",
                false, 0.67f, 0.50f, 0.35f,
                "MenuPopup", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MenuPopup", "FS_Dirt_Land", "MeleeFistImpact", "MenuPopup", "", {"MenuPopup"}, 0.450f},
            {CharacterId::CampCougar, "cougar", "Camp Cougar", "characters/cougar.plb", "",
                "anims/cougar/idle.jan", "anims/cougar/walk.jan", "anims/cougar/tk_loop.jan", "anims/cougar/attack.jan",
                "", "anims/cougar/damagefront.jan", "anims/cougar/confusion.jan", "",
                false, 0.81f, 0.68f, 0.47f,
                "MenuPopup", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MenuPopup", "FS_Dirt_Land", "MeleeFistImpact", "MenuPopup", "", {"MenuPopup"}, 0.78f},
            {CharacterId::ElOdio, "elodio", "El Odio", "characters/bull.plb", "",
                "anims/bull/idle1.jan", "anims/bull/run.jan", "anims/bull/jump.jan", "anims/bull/charge.jan",
                "anims/bull/idle2.jan", "anims/bull/damagedwhilerunning.jan", "anims/bull/hoofing.jan", "",
                false, 0.75f, 0.31f, 0.34f,
                "MenuPopup", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MenuPopup", "FS_Dirt_Land", "MeleeFistImpact", "MenuPopup", "", {"MenuPopup"}, 0.338f},
            {CharacterId::Linda, "linda", "Linda", "characters/lungfish.plb", "",
                "anims/lungfish/lungfishposea_breathe.jan", "anims/lungfish/lungfishwalk.jan", "anims/lungfish/swim.jan", "anims/lungfish/lungfish_hthattack.jan",
                "", "anims/lungfish/debrisdamage.jan", "anims/lungfish/blowair.jan", "",
                false, 0.56f, 0.62f, 0.39f,
                "LLLV001LF", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "LLLV001LF", "FS_Dirt_Land", "MeleeFistImpact", "LLLV001LF|LLAC000LF", "llvoice|cavoice|asvoice", {"LLLV001LF", "LLAC000LF", "CALI006LF"}, 0.247f},
            {CharacterId::MegaCensor, "megacensor", "Mega Censor", "characters/megacensor.plb", "",
                "anims/megacensor/idle.jan", "anims/megacensor/run.jan", "anims/megacensor/run.jan", "anims/megacensor/attack_slow.jan",
                "", "anims/megacensor/rage.jan", "anims/megacensor/laugh.jan", "",
                false, 0.74f, 0.47f, 0.35f,
                "MenuPopup", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MenuPopup", "FS_Dirt_Land", "MeleeFistImpact", "MenuPopup", "", {"MenuPopup"}, 0.18f},
            {CharacterId::CampSquirrel, "squirrel", "Camp Squirrel", "characters/squirrel.plb", "",
                "anims/squirrel/sq_stand_breathe.jan", "anims/squirrel/sq_run.jan", "anims/squirrel/pushed_loop.jan", "anims/squirrel/punch_reaction.jan",
                "anims/squirrel/sq_sit_breathe.jan", "anims/squirrel/sq_take_damage.jan", "anims/squirrel/sq_sit_to_stand.jan", "",
                false, 0.89f, 0.60f, 0.38f,
                "MenuPopup", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MenuPopup", "FS_Dirt_Land", "MeleeFistImpact", "MenuPopup", "", {"MenuPopup"}, 1.00f},
            {CharacterId::CampSalamander, "salamander", "Camp Salamander", "characters/salamander.plb", "",
                "anims/salamander/idle.jan", "anims/salamander/run.jan", "anims/salamander/swim.jan", "anims/salamander/swim.jan",
                "", "anims/salamander/swim.jan", "anims/salamander/swim.jan", "",
                false, 0.50f, 0.70f, 0.52f,
                "MenuPopup", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MenuPopup", "FS_Dirt_Land", "MeleeFistImpact", "MenuPopup", "", {"MenuPopup"}, 1.00f},
            {CharacterId::ColliePainter, "collie", "Collie Painter", "characters/bvpaintercollie.plb", "",
                "anims/streetpainters/breath.jan", "anims/streetpainters/run_bulldog.jan", "anims/streetpainters/paint_bulldog_jump.jan", "anims/streetpainters/recommend1.jan",
                "anims/streetpainters/idle2.jan", "anims/streetpainters/psiblast_reaction.jan", "anims/streetpainters/paint_loop1.jan", "",
                false, 0.79f, 0.34f, 0.25f,
                "BVCO004CL", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "BVCO004CL|BVCO031CL|BVCO059CL", "FS_Dirt_Land", "MeleeFistImpact", "BVCO004CL|BVCO060CL|BVCO059CL", "bvvoice", {"BVCO004CL", "BVCO031CL", "BVCO059CL", "BVCO060CL"}, 0.600f},
            {CharacterId::DalmatianPainter, "dalmatian", "Dalmatian Painter", "characters/bvpainterdalmation.plb", "",
                "anims/streetpainters/breath.jan", "anims/streetpainters/run_bulldog.jan", "anims/streetpainters/paint_bulldog_jump.jan", "anims/streetpainters/recommend1.jan",
                "anims/streetpainters/idle2.jan", "anims/streetpainters/psiblast_reaction.jan", "anims/streetpainters/paint_loop1.jan", "",
                false, 0.85f, 0.84f, 0.29f,
                "BVDA006DA", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "BVDA006DA|BVDA025DA|BVDA000DA", "FS_Dirt_Land", "MeleeFistImpact", "BVDA006DA|BVDA048DA|BVDA025DA", "bvvoice", {"BVDA006DA", "BVDA025DA", "BVDA000DA", "BVDA018DA"}, 0.562f},
            {CharacterId::StBernardPainter, "stbernard", "St. Bernard Painter", "characters/bvpainterstbernard.plb", "",
                "anims/streetpainters/breath.jan", "anims/streetpainters/run_bulldog.jan", "anims/streetpainters/paint_bulldog_jump.jan", "anims/streetpainters/recommend1.jan",
                "anims/streetpainters/idle2.jan", "anims/streetpainters/psiblast_reaction.jan", "anims/streetpainters/paint_loop1.jan", "",
                false, 0.85f, 0.61f, 0.24f,
                "BVST061SB", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "BVST061SB|BVST007SB|BVST001SB", "FS_Dirt_Land", "MeleeFistImpact", "BVST061SB|BVST007SB|BVWX020SB", "bvvoice", {"BVST061SB", "BVST007SB", "BVST001SB", "BVWX020SB"}, 0.600f},
            {CharacterId::Lampita, "lampita", "Lampita Pasionado", "characters/flamencodancer.plb", "",
                "anims/flamencodancer/fldancer_breathe.jan", "anims/flamencodancer/fldancer_dance.jan", "anims/flamencodancer/cheerleader_cheer.jan", "anims/flamencodancer/fldancer_throwrose.jan",
                "", "anims/flamencodancer/lampita_cry.jan", "anims/flamencodancer/fldancer_dance.jan", "",
                false, 0.85f, 0.20f, 0.23f,
                "BVCH003LA", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "BVCH003LA|BVDO035LA|BVCH020LA", "FS_Dirt_Land", "MeleeFistImpact", "BVCH003LA|BVCH020LA|BVDO035LA", "bvvoice", {"BVCH003LA", "BVDO035LA", "BVCH020LA", "BVCH010LA"}, 0.488f},
            {CharacterId::BigCensor, "bigcensor", "Big Censor", "characters/censorlevel2.plb", "",
                "anims/censor2l/idle.jan", "anims/censor2l/run.jan", "anims/censor2l/jump_loop.jan", "anims/censor2l/shoot_attack.jan",
                "", "anims/censor2l/staggerfront.jan", "anims/censor2l/clipboardsweep.jan", "anims/censor2l/jump_end.jan",
                false, 0.55f, 0.29f, 0.32f,
                "censor_no1", "TightropeJump", "DoubleJumpBubble", "MeatPunch|MeleeFistImpact",
                "censor_no1|censor_no2|censor_no3", "FS_Dirt_Land", "MeleeFistImpact", "censor_no1|censor_no2|censor_no3", "commonmentalfx|commonmenfxmem", {"censor_no1", "censor_no2", "censor_no3"}, 0.68f},
            {CharacterId::BombCensor, "bombcensor", "Bomb Censor", "characters/censorsuicide.plb", "",
                "anims/censor1l/idle1.jan", "anims/censor1l/run3.jan", "anims/censor1l/jump_loop.jan", "anims/censor1l/melee4.jan",
                "", "anims/censor1l/damagefront_med.jan", "anims/censor1l/scold.jan", "anims/censor1l/jump_end.jan",
                false, 0.94f, 0.54f, 0.24f,
                "SuicideCensorScream", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "SuicideCensorScream|SuicideCensorWindup", "FS_Dirt_Land", "MeleeFistImpact", "SuicideCensorScream|SuicideCensorChase", "commonmentalfx|commonmenfxmem", {"SuicideCensorScream", "SuicideCensorWindup"}, 1.00f},
            {CharacterId::Pokeylope, "pokeylope", "Mr. Pokeylope", "characters/pokeylope.plb", "",
                "anims/pokeylope/pokeylope_idle.jan", "anims/pokeylope/pokeylope_walk.jan", "anims/pokeylope/pokeylope_flail.jan", "anims/pokeylope/pokeylope_chewing.jan",
                "", "anims/pokeylope/pokeylope_flail.jan", "anims/pokeylope/pokeylopebrainless.jan", "",
                false, 0.56f, 0.68f, 0.38f,
                "ASSH013PL", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "ASSH013PL|ASAA001PL|ASAA013PL", "FS_Dirt_Land", "MeleeFistImpact", "ASAA013PL|ASAA001PL|ASAA009PL", "asvoice", {"ASSH013PL", "ASAA001PL", "ASAA013PL", "ASAA009PL"}, 2.00f},
            {CharacterId::Milkman, "milkman", "The Milkman", "characters/milkman_andmilkcrate.plb", "",
                "anims/boyd/boydmilkcrate/asmi_boyd_breathe_loop.jan", "anims/boyd/boydmilkcrate/asmi_boyd_walk.jan", "anims/boyd/boydmilkcrate/asmi_tk.jan", "anims/boyd/boydmilkcrate/asmi_boyd_bottlethrow.jan",
                "anims/boyd/boydmilkcrate/asmi_boyd_breathe_loop.jan", "anims/boyd/boydmilkcrate/asmi_flinch.jan", "anims/boyd/boydmilkcrate/asmi_confusion.jan", "",
                false, 0.91f, 0.93f, 0.96f,
                "ASAY008BO", "TightropeJump", "DoubleJumpBubble", "FireBlast|MeleeFistImpact",
                "ASAY008BO|ASAY004BO|ASAY010BO", "FS_Dirt_Land", "MeleeFistImpact", "ASAY008BO|ASBR123BO|ASBR188BO", "asvoice|mmvoice|asgrvoice", {"ASAY008BO", "ASAY004BO", "ASAY010BO", "ASCA036BO"}, 1.00f},
            {CharacterId::PigtailDancer, "pigtaildancer", "Pigtail Dancer", "characters/dancera.plb", "",
                "anims/milladancers/dancer_idle.jan", "anims/milladancers/dancer_strut.jan", "anims/milladancers/dancer_psi_float.jan", "anims/milladancers/dancer_cheering.jan",
                "anims/milladancers/dancer_chillin.jan", "anims/milladancers/dancer_psi_react.jan", "anims/milladancers/dancer_dee_lite_dance_loop.jan", "anims/milladancers/dancer_psi_float_landing.jan",
                false, 0.56f, 0.53f, 0.84f,
                "MIDD004DN", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MIDD004DN|MIDD001DN|MIDD003DN", "FS_Dirt_Land", "MeleeFistImpact", "MIDD001DN|MIDD003DN|MIDD002DN", "mivoice", {"MIDD004DN", "MIDD001DN", "MIDD003DN", "MIDD005DN"}, 0.750f},
            {CharacterId::AfroDancer, "afrodancer", "Afro Dancer", "characters/dancerb.plb", "",
                "anims/milladancers/dancer_idle.jan", "anims/milladancers/dancer_strut.jan", "anims/milladancers/dancer_psi_float.jan", "anims/milladancers/dancer_cheering.jan",
                "anims/milladancers/dancer_chillin.jan", "anims/milladancers/dancer_psi_react.jan", "anims/milladancers/dancer_dee_lite_dance_loop.jan", "anims/milladancers/dancer_psi_float_landing.jan",
                false, 0.82f, 0.18f, 0.55f,
                "MIDD003DN", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MIDD003DN|MIDD004DN|MIDD002DN", "FS_Dirt_Land", "MeleeFistImpact", "MIDD003DN|MIDD001DN|MIDD002DN", "mivoice", {"MIDD003DN", "MIDD004DN", "MIDD002DN", "MIDD005DN"}, 0.750f},
            {CharacterId::ConeDancer, "conedancer", "Cone Hat Dancer", "characters/dancerd.plb", "",
                "anims/milladancers/dancer_idle.jan", "anims/milladancers/dancer_strut.jan", "anims/milladancers/dancer_psi_float.jan", "anims/milladancers/dancer_cheering.jan",
                "anims/milladancers/dancer_chillin.jan", "anims/milladancers/dancer_psi_react.jan", "anims/milladancers/dancer_dee_lite_dance_loop.jan", "anims/milladancers/dancer_psi_float_landing.jan",
                false, 0.89f, 0.38f, 0.23f,
                "MIDD005DN", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MIDD005DN|MIDD002DN|MIDD004DN", "FS_Dirt_Land", "MeleeFistImpact", "MIDD002DN|MIDD001DN|MIDD003DN", "mivoice", {"MIDD005DN", "MIDD002DN", "MIDD004DN", "MIDD019DN"}, 0.750f},
            {CharacterId::TopHatDancer, "tophatdancer", "Top Hat Dancer", "characters/dancere.plb", "",
                "anims/milladancers/dancer_idle.jan", "anims/milladancers/dancer_strut.jan", "anims/milladancers/dancer_psi_float.jan", "anims/milladancers/dancer_cheering.jan",
                "anims/milladancers/dancer_chillin.jan", "anims/milladancers/dancer_psi_react.jan", "anims/milladancers/dancer_dee_lite_dance_loop.jan", "anims/milladancers/dancer_psi_float_landing.jan",
                false, 0.42f, 0.31f, 0.82f,
                "MIDD004DN", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "MIDD004DN|MIDD003DN|MIDD001DN", "FS_Dirt_Land", "MeleeFistImpact", "MIDD001DN|MIDD002DN|MIDD003DN", "mivoice", {"MIDD004DN", "MIDD003DN", "MIDD001DN", "MIDD019DN"}, 0.750f},
            {CharacterId::LungfishZealot, "zealot", "Lungfish Zealot", "characters/lfcminizealot.plb", "",
                "anims/lungfish_citizens/lfcmini_idle.jan", "anims/lungfish_citizens/lfcmini_run.jan", "anims/lungfish_citizens/lfcmini_run.jan", "anims/lungfish_citizens/lfcmini_freedom.jan",
                "", "anims/lungfish_citizens/lfcmini_talk2.jan", "anims/lungfish_citizens/lfcmini_talk.jan", "",
                false, 0.31f, 0.53f, 0.79f,
                "LOCP029LC", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "LOCP029LC|LOCP007LC|LOCP003LC", "FS_Dirt_Land", "MeleeFistImpact", "LOCP029LC|LOCP005LC|LOCP010LC", "lovoice|cavoice", {"LOCP029LC", "LOCP007LC", "LOCP003LC"}, 6.00f},
            {CharacterId::LungfishOfficer, "lungfishofficer", "Lungfish Officer", "characters/lowrezlfcpoliceman.plb", "",
                "anims/lungfish_citizens/zealot_breathe.jan", "anims/lungfish_citizens/lfc_run_policeman.jan", "anims/lungfish_citizens/zealot_jump.jan", "anims/lungfish_citizens/zealot_pointr.jan",
                "", "anims/lungfish_citizens/lfc_tumble.jan", "anims/lungfish_citizens/zealot_talk.jan", "",
                false, 0.18f, 0.50f, 0.53f,
                "LOIN001LP", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "LOIN001LP|LOIN003LP|LOIN005LP", "FS_Dirt_Land", "MeleeFistImpact", "LOIN005LP|LOIN001LP", "lovoice", {"LOIN001LP", "LOIN003LP", "LOIN005LP"}, 6.00f},
            {CharacterId::LungfishLady, "lungfishlady", "Lungfish Lady", "characters/lowrezlfcwoman.plb", "",
                "anims/lungfish_citizens/idle1_woman.jan", "anims/lungfish_citizens/lfc_run_woman.jan", "anims/lungfish_citizens/psycoop_woman_jump.jan", "anims/lungfish_citizens/psycoop_woman_point.jan",
                "", "anims/lungfish_citizens/lfc_tumble_woman.jan", "anims/lungfish_citizens/psycoop_woman_talk.jan", "",
                false, 0.79f, 0.47f, 0.25f,
                "LOIN002LY", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "LOIN002LY|LOIN004LY", "FS_Dirt_Land", "MeleeFistImpact", "LOIN004LY|LOIN002LY", "lovoice", {"LOIN002LY", "LOIN004LY"}, 6.00f},
            {CharacterId::LungfishGent, "lungfishgent", "Lungfish Gentleman", "characters/lowrezlfctophat.plb", "",
                "anims/lungfish_citizens/zealot_breathe.jan", "anims/lungfish_citizens/lfc_run.jan", "anims/lungfish_citizens/zealot_jump.jan", "anims/lungfish_citizens/zealot_pointr.jan",
                "", "anims/lungfish_citizens/lfc_tumble.jan", "anims/lungfish_citizens/zealot_talk.jan", "",
                false, 0.49f, 0.29f, 0.59f,
                "LOCP012LC", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "LOCP012LC|LOCP002LC|LOCP010LC", "FS_Dirt_Land", "MeleeFistImpact", "LOCP029LC|LOCP027LC|LOCP005LC", "lovoice|cavoice", {"LOCP012LC", "LOCP002LC", "LOCP010LC", "LOCP036LC"}, 5.00f},
            {CharacterId::Hellhound, "hellhound", "Hellhound", "characters/hound.plb", "",
                "anims/hounds/houndidle.jan", "anims/hounds/houndrun.jan", "anims/hounds/tk.jan", "anims/hounds/houndattack.jan",
                "", "anims/hounds/hounddamagefront.jan", "anims/hounds/fireblast_loop.jan", "",
                false, 0.27f, 0.34f, 0.72f,
                "HellhoundAlert", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "HellhoundAlert", "FS_Dirt_Land", "MeleeFistImpact", "HellhoundAlert|HellhoundCharge", "thfx", {"HellhoundAlert"}, 1.00f},
            {CharacterId::Thistle, "thistle", "Thistle", "characters/thistle.plb", "",
                "anims/thistles/thistleidle.jan", "anims/thistles/thistlewalk.jan", "anims/thistles/act1_loop.jan", "anims/thistles/thistlebasicmelee.jan",
                "", "anims/thistles/thistledizzy.jan", "anims/thistles/thistletalk.jan", "",
                false, 0.66f, 0.79f, 0.24f,
                "THAJ007HT", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "THAJ007HT|THAK010HT|THSN021HT", "FS_Dirt_Land", "MeleeFistImpact", "THAJ007HT|THAK010HT|THSD114HT", "thvoice", {"THAJ007HT", "THAK010HT", "THSN021HT", "THCH002HT"}, 1.00f},
            {CharacterId::HappyFlower, "flower", "Happy Flower", "characters/flower.plb", "",
                "anims/flowers/breathe.jan", "anims/flowers/flowwalk2.jan", "anims/flowers/act1_loop.jan", "anims/flowers/flowtalk2.jan",
                "", "anims/flowers/flowerflinch.jan", "anims/flowers/flowdance2.jan", "",
                false, 0.27f, 0.78f, 0.87f,
                "THCG007HF", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "THCG007HF|THSD034HF|THBG005HF", "FS_Dirt_Land", "MeleeFistImpact", "THSD034HF|THSD036HF|THSD104HF", "thvoice", {"THCG007HF", "THSD034HF", "THBG005HF", "THSD104HF"}, 1.00f},
            {CharacterId::HappyPuppy, "puppy", "Happy Puppy", "characters/puppies.plb", "",
                "anims/puppies/idle.jan", "anims/puppies/puppiesprance.jan", "anims/puppies/jumpon.jan", "anims/puppies/puppieslick.jan",
                "", "anims/puppies/flinch.jan", "anims/puppies/puppieslick.jan", "",
                false, 0.81f, 0.61f, 0.29f,
                "THBZ001HF", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "THBZ001HF|THBZ004HF|THSD034HF", "FS_Dirt_Land", "MeleeFistImpact", "THBZ001HF|THBZ002HF|THBZ004HF", "thvoice", {"THBZ001HF", "THBZ004HF", "THSD034HF"}, 1.00f},
            {CharacterId::Harpy, "harpy", "Harpy", "characters/harpie.plb", "",
                "anims/harpies/harpiesflying.jan", "anims/harpies/harpiesflying.jan", "anims/harpies/harpiesflying.jan", "anims/harpies/harpiesshoot.jan",
                "", "anims/harpies/harpiesdropdownprep.jan", "anims/harpies/harpiesscreamloop.jan", "",
                false, 0.54f, 0.25f, 0.76f,
                "HarpyYank", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "HarpyYank", "FS_Dirt_Land", "MeleeFistImpact", "HarpyYank", "thfx", {"HarpyYank"}, 1.00f},
            {CharacterId::HappyBird, "birdie", "Happy Bird", "characters/birdie.plb", "",
                "anims/birdies/flying.jan", "anims/birdies/flying.jan", "anims/birdies/flying.jan", "anims/birdies/firestarting.jan",
                "", "anims/birdies/flinch.jan", "anims/birdies/flyingchirping.jan", "",
                false, 0.38f, 0.71f, 0.88f,
                "THBG009HF", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "THBG009HF|THSD034HF|THAX001HF", "FS_Dirt_Land", "MeleeFistImpact", "THSD034HF|THSD039HF|THBG009HF", "thvoice", {"THBG009HF", "THSD034HF", "THAX001HF"}, 1.00f},
            {CharacterId::BucketOfSnails, "snails", "Bucket of Snails", "characters/ww_bucketofsnails.plb", "",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/walk.jan", "anims/ww_pieces/hop.jan", "anims/ww_pieces/fight_loop.jan",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/wobble.jan", "anims/ww_pieces/talk1.jan", "",
                false, 0.72f, 0.63f, 0.45f,
                "WWAO002SN", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "WWAO002SN|WWAQ000SN|WWAO001SN", "FS_Dirt_Land", "MeleeFistImpact", "WWBC003SN|WWAQ000SN|WWAO001SN", "wwvoice", {"WWAO002SN", "WWAQ000SN", "WWAO001SN"}, 0.75f},
            {CharacterId::Carpenter, "carpenter", "Waterloo Carpenter", "characters/ww_carpenter.plb", "",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/walk.jan", "anims/ww_pieces/hop.jan", "anims/ww_pieces/fight_loop.jan",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/wobble.jan", "anims/ww_pieces/talk1.jan", "",
                false, 0.81f, 0.68f, 0.42f,
                "WWAK002CN", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "WWAK002CN|WWAR001CN|WWAX002CN", "FS_Dirt_Land", "MeleeFistImpact", "WWAX002CN|WWAR001CN|WWAR010CN", "wwvoice", {"WWAK002CN", "WWAR001CN", "WWAX002CN", "WWAF001CN"}, 0.80f},
            {CharacterId::PeasantMilitia, "militia", "Peasant Militia", "characters/ww_militia.plb", "",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/walk.jan", "anims/ww_pieces/hop.jan", "anims/ww_pieces/fight_loop.jan",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/wobble.jan", "anims/ww_pieces/talk1.jan", "",
                false, 0.66f, 0.39f, 0.18f,
                "WWAS004MM", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "WWAS004MM|WWAS001MM|WWBC002MM", "FS_Dirt_Land", "MeleeFistImpact", "WWAS004MM|WWBC002MM", "wwvoice", {"WWAS004MM", "WWAS001MM", "WWBC002MM"}, 0.80f},
            {CharacterId::WaterlooSoldier, "soldier", "Waterloo Soldier", "characters/ww_soldier.plb", "",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/walk.jan", "anims/ww_pieces/hop.jan", "anims/ww_pieces/fight_loop.jan",
                "anims/ww_pieces/idle.jan", "anims/ww_pieces/wobble.jan", "anims/ww_pieces/talk1.jan", "",
                false, 0.30f, 0.47f, 0.77f,
                "WWAW002SD", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "WWAW002SD|WWBS005SD|WWAV002SD", "FS_Dirt_Land", "MeleeFistImpact", "WWAW002SD|WWAV002SD|WWBS005SD", "wwvoice", {"WWAW002SD", "WWBS005SD", "WWAV002SD"}, 0.60f},
            {CharacterId::WalkingCannon, "cannon", "Walking Cannon", "characters/walkingcannon.plb", "",
                "anims/ww_walkingcannon/idlea.jan", "anims/ww_walkingcannon/walk.jan", "anims/ww_walkingcannon/tk_loop.jan", "anims/ww_walkingcannon/shoot.jan",
                "", "anims/ww_walkingcannon/flincha_start.jan", "anims/ww_walkingcannon/retreat.jan", "",
                false, 0.42f, 0.35f, 0.53f,
                "SnailCannonUp", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "SnailCannonUp", "FS_Dirt_Land", "MeleeFistImpact", "SnailCannonUp", "wwfx", {"SnailCannonUp"}, 0.50f},
            {CharacterId::Nightmare, "nightmare", "Nightmare", "characters/demon.plb", "",
                "anims/demon/demon_breathe_arms.jan", "anims/demon/demon_walk_fwd.jan", "anims/demon/demon_arms_out.jan", "anims/demon/demon_attack_arms.jan",
                "", "anims/demon/censor_take_damage_arms.jan", "anims/demon/demon_arms_out.jan", "",
                false, 0.42f, 0.23f, 0.66f,
                "DemonIdle", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "DemonIdle", "FS_Dirt_Land", "MeleeFistImpact", "DemonIdle", "commonmentalfx|commonmenfxmem", {"DemonIdle"}, 0.65f},
            {CharacterId::AsylumRat, "rat", "Asylum Rat", "characters/as_rat.plb", "",
                "anims/as_rat/idle.jan", "anims/as_rat/run.jan", "anims/as_rat/tk.jan", "anims/as_rat/explode.jan",
                "", "anims/as_rat/confusion.jan", "anims/as_rat/invisiblereaction.jan", "",
                false, 0.60f, 0.44f, 0.38f,
                "ConfusionRatIdle", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "ConfusionRatIdle", "FS_Dirt_Land", "MeleeFistImpact", "ConfusionRatIdle", "asfx", {"ConfusionRatIdle"}, 1.00f},
            {CharacterId::CircusRabbit, "rabbit", "Circus Rabbit", "characters/meatcircus_bunny.plb", "",
                "anims/meatcircus_bunny/alert_idle.jan", "anims/meatcircus_bunny/jump.jan", "anims/meatcircus_bunny/bunnyfly_loop.jan", "anims/meatcircus_bunny/pickupidle_eartwitch.jan",
                "", "anims/meatcircus_bunny/confusion.jan", "anims/meatcircus_bunny/eartwitch_idle.jan", "anims/meatcircus_bunny/fly_land.jan",
                false, 0.95f, 0.72f, 0.74f,
                "BunnyHop", "TightropeJump", "DoubleJumpBubble", "BunnyPunch|MeleeFistImpact",
                "BunnyHop", "FS_Dirt_Land", "MeleeFistImpact", "BunnyHop", "nifx", {"BunnyHop"}, 1.00f},
            {CharacterId::Seagull, "seagull", "Seagull", "characters/seagull.plb", "",
                "anims/seagull/lookaround01.jan", "anims/seagull/walk.jan", "anims/seagull/fly.jan", "anims/seagull/peckfish.jan",
                "", "anims/seagull/confusion_loop.jan", "anims/seagull/lookaround02.jan", "anims/seagull/land.jan",
                false, 0.79f, 0.83f, 0.86f,
                "SeagullIdle", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "SeagullIdle", "FS_Dirt_Land", "MeleeFistImpact", "SeagullIdle", "cafx", {"SeagullIdle"}, 1.00f},
            {CharacterId::AsylumCrow, "crow", "Asylum Crow", "characters/crow.plb", "",
                "anims/crows/stand.jan", "anims/crows/hop.jan", "anims/crows/fly_loop.jan", "anims/crows/peckingground.jan",
                "", "anims/crows/alarmed.jan", "anims/crows/lookaround.jan", "anims/crows/fly_end.jan",
                false, 0.35f, 0.37f, 0.55f,
                "CrowAngry", "TightropeJump", "DoubleJumpBubble", "MeleeFistImpact",
                "CrowAngry", "FS_Dirt_Land", "MeleeFistImpact", "CrowAngry", "asfx", {"CrowAngry"}, 1.00f},
        };
        return kBuiltins;
    }

    // Animation for an Emote Wheel slot (0..7), always from the character's own skeleton.
    static std::string select_emote_anim(const CharacterDefinition& cdef, int slot) {
        const int s = ((slot % 8) + 8) % 8;
        const std::string& emote = cdef.npc_emote_anim;
        // Campers with a dance of their own keep it
        if (s == 2 && emote.rfind("anims/campkids/dance", 0) == 0) return emote;
        const std::string rig_path = cdef.uses_raz_rig ? std::string("anims/dartnew/")
                                   : !cdef.npc_move_anim.empty() ? cdef.npc_move_anim : cdef.npc_idle_anim;
        // Lili shares the campers' run cycle but not their skeleton, so check her emote folder first
        for (const std::string& path : {emote, rig_path}) {
            for (const auto& row : kEmoteAnimRows) {
                if (path.rfind(row.rig_prefix, 0) != 0) continue;
                if (!row.slots[s].empty()) return std::string(row.slots[s]);
            }
        }
        // Every slot is filled, and a test keeps it so. A new character still gets a gesture of its own.
        return !emote.empty() ? emote : cdef.npc_idle_anim;
    }

    // Prefer a compatible gesture that does not repeat the pointing pose in character previews.
    static std::string select_preview_anim(const CharacterDefinition& cdef) {
        const std::string wave = select_emote_anim(cdef, 0);
        if (wave.find("point") == std::string::npos) return wave;
        constexpr int slots[] = {2, 1, 4, 6, 7};
        const std::size_t start = static_cast<std::size_t>(cdef.id) % 5;
        for (std::size_t i = 0; i < 5; ++i) {
            const std::string anim = select_emote_anim(cdef, slots[(start + i) % 5]);
            if (!anim.empty() && anim.find("point") == std::string::npos) return anim;
        }
        return wave;
    }

    struct EmoteVoice {
        std::string cue;
        std::string bank; // Sound banks holding the cue, separated by |, or "" when it is always loaded
    };

    // Line or sound for an Emote Wheel slot (0..7). A line that means something else is worse than
    // none, so without one that fits, the character makes a sound.
    static EmoteVoice select_emote_voice(const CharacterDefinition& cdef, int slot) {
        const int s = ((slot % 8) + 8) % 8;
        const auto split = [](std::string_view pick) {
            const std::size_t at = pick.find('@');
            return EmoteVoice{std::string(pick.substr(0, at)),
                              at == std::string_view::npos ? std::string() : std::string(pick.substr(at + 1))};
        };
        for (const auto& row : kEmoteSoundRows) {
            if (row.character == cdef.short_name && !row.slots[s].empty()) {
                return {std::string(row.slots[s]), std::string(row.bank)};
            }
        }
        const std::string first = cdef.sfx_emote.substr(0, cdef.sfx_emote.find('|'));
        // Voice cues are named AAAA000XX, where XX is the speaker
        if (first.size() == 9 && first.find_first_of("0123456789") == 4) {
            for (const auto& row : kEmoteCueRows) {
                if (row.speaker != first.substr(7)) continue;
                // A happy line also says well done
                const std::string_view pick = s == 7 && row.slots[s].empty() ? row.slots[1] : row.slots[s];
                if (!pick.empty()) return split(pick);
                break;
            }
        }
        return split(kSharedEmoteSounds[s]);
    }

    // Choose a gesture and a spoken line from the same emote when the character has one.
    static int select_preview_dialogue_slot(const CharacterDefinition& cdef) {
        constexpr int slots[] = {0, 1, 2, 4, 6, 7, 5};
        const std::size_t start = static_cast<std::size_t>(cdef.id) % 7;
        const auto dialogue_id = [](const std::string& cue) {
            if (cue.size() != 9) return false;
            for (std::size_t i = 0; i < cue.size(); ++i) {
                const char c = cue[i];
                if (i >= 4 && i < 7 ? (c < '0' || c > '9') : (c < 'A' || c > 'Z')) return false;
            }
            return true;
        };
        for (std::size_t i = 0; i < 7; ++i) {
            const int slot = slots[(start + i) % 7];
            const auto voice = select_emote_voice(cdef, slot);
            const auto anim = select_emote_anim(cdef, slot);
            if (!dialogue_id(voice.cue) || anim.empty() || anim.find("point") != std::string::npos) continue;
            if (dialogue_id(cdef.sfx_select) && voice.cue.substr(7) != cdef.sfx_select.substr(7)) continue;
            return slot;
        }
        return -1;
    }

    static std::string select_emote_voice_cue(const CharacterDefinition& cdef, int slot) {
        return select_emote_voice(cdef, slot).cue;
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
