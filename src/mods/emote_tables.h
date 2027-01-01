#pragma once

// Emote Wheel lookup tables: which animation and which voice line each slot plays.
// Slots: 0 Wave, 1 Cheer, 2 Dance, 3 Taunt, 4 Laugh, 5 Help, 6 Follow, 7 GG.
//
// Cue names were matched to slots by what the line says in the game's own English string
// tables. "" means the character has no line that fits. Then the sound that everyone
// shares for that emote plays; see select_emote_voice.

#include <string_view>

namespace psycoop {

struct EmoteAnimRow {
    std::string_view rig_prefix;   // Animation folder that identifies the skeleton
    std::string_view slots[8];     // Every slot needs one: a test fails when a character has a gap
};

struct EmoteCueRow {
    std::string_view speaker;      // Two-letter speaker code that ends every voice cue name
    std::string_view slots[8];     // "CUE@bank"; the bank must be loaded for the cue to be heard
};

struct EmoteSoundRow {
    std::string_view character;    // Short name in character_registry.h
    std::string_view bank;         // Banks holding the cues, separated by |, or "" when always loaded
    std::string_view slots[8];     // All eight, so nothing falls through to a line
};

inline constexpr EmoteAnimRow kEmoteAnimRows[] = {
    {"anims/dartnew/", {"anims/dartnew/idle_bowandwave.jan", "anims/dartnew/victory.jan", "anims/dartnew/dance01.jan", "anims/dartnew/rail_taunt_spineja_1.jan", "anims/dartnew/rail_taunt_spineja_1.jan", "anims/dartnew/cower.jan", "anims/dartnew/gesture02.jan", "anims/dartnew/victorydance.jan"}},
    {"anims/campkids/", {"anims/campkids/psycoop_wave.jan", "anims/campkids/jumpjoy01.jan", "anims/campkids/dance01.jan", "anims/campkids/angry_phoebe.jan", "anims/campkids/laugh01.jan", "anims/campkids/cower01.jan", "anims/campkids/elka_comehere.jan", "anims/campkids/psycoop_yes.jan"}},
    {"anims/lili/", {"anims/lili/lilia_talk01.jan", "anims/lili/psycoop_jump.jan", "anims/lili/psycoop_dance.jan", "anims/lili/psycoop_taunt.jan", "anims/lili/psycoop_laugh.jan", "anims/lili/psycoop_cower.jan", "anims/lili/psycoop_follow.jan", "anims/lili/smellflower.jan"}},
    {"anims/dogen/", {"anims/dogen/psycoop_wave.jan", "anims/dogen/celebrate.jan", "anims/dogen/psycoop_dance.jan", "anims/dogen/treemad.jan", "anims/dogen/psycoop_laugh.jan", "anims/dogen/cower1.jan", "anims/dogen/psycoop_follow.jan", "anims/dogen/celebrate.jan"}},
    {"anims/sasha/", {"anims/sasha/sashagesture1.jan", "anims/sasha/sashagesture2.jan", "anims/sasha/psycoop_dance.jan", "anims/sasha/sashapose2.jan", "anims/sasha/psycoop_laugh.jan", "anims/sasha/psycoop_cower.jan", "anims/sasha/psycoop_follow.jan", "anims/sasha/sashagesture3.jan"}},
    {"anims/milla/", {"anims/milla/milla_talk.jan", "anims/milla/milla_danceloop03.jan", "anims/milla/milla_danceloop01.jan", "anims/milla/milla_psi_move.jan", "anims/milla/psycoop_laugh.jan", "anims/milla/psycoop_cower.jan", "anims/milla/psycoop_follow.jan", "anims/milla/milla_danceloop02.jan"}},
    {"anims/janitor/", {"anims/janitor/talk1.jan", "anims/janitor/a_viola_scout.jan", "anims/janitor/psycoop_dance.jan", "anims/janitor/talk_brandishfistrt.jan", "anims/janitor/psycoop_laugh.jan", "anims/janitor/psycoop_cower.jan", "anims/janitor/psycoop_follow.jan", "anims/janitor/a_headnod_scout.jan"}},
    {"anims/coach/", {"anims/coach/coach_talk.jan", "anims/coach/yourlatesoldier.jan", "anims/coach/psycoop_dance.jan", "anims/coach/coach_point_yell_l.jan", "anims/coach/psycoop_laugh.jan", "anims/coach/psycoop_cower.jan", "anims/coach/psycoop_follow.jan", "anims/coach/coach_talk.jan"}},
    // The Milkman's crate gives him more joints than Boyd, so Boyd's rows must stay below this one
    {"anims/boyd/boydmilkcrate/", {"anims/boyd/boydmilkcrate/asmi_confusion.jan", "anims/boyd/boydmilkcrate/asmi_tk.jan", "anims/boyd/boydmilkcrate/asmi_firestarting.jan", "anims/boyd/boydmilkcrate/throwcocktail.jan", "anims/boyd/boydmilkcrate/asmi_confusion.jan", "anims/boyd/boydmilkcrate/asmi_boyd_freeze.jan", "anims/boyd/boydmilkcrate/psycoop_follow.jan", "anims/boyd/boydmilkcrate/asmi_firestarting.jan"}},
    {"anims/boyd/", {"anims/boyd/boydchalk_talk02.jan", "anims/boyd/boydchalk_rant02.jan", "anims/boyd/psycoop_dance.jan", "anims/boyd/boydchalk_rant01.jan", "anims/boyd/psycoop_laugh.jan", "anims/boyd/psycoop_cower.jan", "anims/boyd/psycoop_follow.jan", "anims/boyd/boydchalk_talk03.jan"}},
    {"anims/bobby/", {"anims/bobby/psycoop_point.jan", "anims/bobby/a_taunt02.jan", "anims/bobby/psycoop_dance.jan", "anims/bobby/a_taunt01.jan", "anims/bobby/psycoop_laugh.jan", "anims/bobby/cower.jan", "anims/bobby/psycoop_follow.jan", "anims/bobby/talk_loop.jan"}},
    {"anims/shegore/", {"anims/shegore/poseb_talk1.jan", "anims/shegore/inawe_yesnod.jan", "anims/shegore/psycoop_dance.jan", "anims/shegore/shegortauntlobato.jan", "anims/shegore/psycoop_laugh.jan", "anims/shegore/psycoop_cower.jan", "anims/shegore/psycoop_follow.jan", "anims/shegore/inawe_yesnod.jan"}},
    {"anims/gman/", {"anims/gman/signwave.jan", "anims/gman/plungertrumpet.jan", "anims/gman/flowersguitar.jan", "anims/gman/rollingpinwall.jan", "anims/gman/psycoop_laugh.jan", "anims/gman/psycoop_cower.jan", "anims/gman/psycoop_follow.jan", "anims/gman/phonetalk.jan"}},
    {"anims/gloria/", {"anims/gloria/gloriaidlewave.jan", "anims/gloria/gloriaidlebow.jan", "anims/gloria/psycoop_dance.jan", "anims/gloria/talkangry2.jan", "anims/gloria/psycoop_laugh.jan", "anims/gloria/psycoop_cower.jan", "anims/gloria/psycoop_follow.jan", "anims/gloria/gloriaidlebow.jan"}},
    {"anims/fred_bonaparte/", {"anims/fred_bonaparte/fred_generictalk.jan", "anims/fred_bonaparte/fred_talkconfident.jan", "anims/fred_bonaparte/psycoop_dance.jan", "anims/fred_bonaparte/fred_shout_orders.jan", "anims/fred_bonaparte/psycoop_laugh.jan", "anims/fred_bonaparte/psycoop_cower.jan", "anims/fred_bonaparte/psycoop_follow.jan", "anims/fred_bonaparte/fred_talkconfident.jan"}},
    {"anims/benny/", {"anims/benny/psycoop_wave.jan", "anims/benny/psycoop_jump.jan", "anims/benny/psycoop_dance.jan", "anims/benny/punch.jan", "anims/benny/psycoop_laugh.jan", "anims/benny/scared.jan", "anims/benny/psycoop_follow.jan", "anims/benny/talk.jan"}},
    {"anims/napoleon/", {"anims/napoleon/talk1_loop.jan", "anims/napoleon/napoleon_shoutorders.jan", "anims/napoleon/psycoop_dance.jan", "anims/napoleon/napoleon_shoutorders.jan", "anims/napoleon/psycoop_laugh.jan", "anims/napoleon/psycoop_cower.jan", "anims/napoleon/psycoop_follow.jan", "anims/napoleon/talk3_loop.jan"}},
    {"anims/kid_coach/", {"anims/kid_coach/kidcoach_talka.jan", "anims/kid_coach/psycoop_jump.jan", "anims/kid_coach/psycoop_dance.jan", "anims/kid_coach/kidcoach_chase_bunny.jan", "anims/kid_coach/psycoop_laugh.jan", "anims/kid_coach/psycoop_cower.jan", "anims/kid_coach/psycoop_follow.jan", "anims/kid_coach/kidcoach_talk.jan"}},
    {"anims/luchalibre/", {"anims/luchalibre/talk1.jan", "anims/luchalibre/victory_loop.jan", "anims/luchalibre/victory_loop2.jan", "anims/luchalibre/berserker.jan", "anims/luchalibre/psycoop_laugh.jan", "anims/luchalibre/psycoop_cower.jan", "anims/luchalibre/psycoop_follow.jan", "anims/luchalibre/armsraised.jan"}},
    {"anims/edgar_teglee/", {"anims/edgar_teglee/happylook_talk.jan", "anims/edgar_teglee/happylook.jan", "anims/edgar_teglee/psycoop_dance.jan", "anims/edgar_teglee/edgarshakeheadloop.jan", "anims/edgar_teglee/psycoop_laugh.jan", "anims/edgar_teglee/psycoop_cower.jan", "anims/edgar_teglee/psycoop_follow.jan", "anims/edgar_teglee/happylook.jan"}},
    {"anims/orderly/", {"anims/orderly/crispin_generic_talka.jan", "anims/orderly/psycoop_jump.jan", "anims/orderly/psycoop_dance.jan", "anims/orderly/ord_taunt.jan", "anims/orderly/psycoop_laugh.jan", "anims/orderly/psycoop_cower.jan", "anims/orderly/psycoop_follow.jan", "anims/orderly/crispin_generic_talka.jan"}},
    {"anims/becky/", {"anims/becky/gesture01.jan", "anims/becky/gesture03.jan", "anims/becky/psycoop_dance.jan", "anims/becky/gesture04.jan", "anims/becky/psycoop_laugh.jan", "anims/becky/psycoop_cower.jan", "anims/becky/psycoop_follow.jan", "anims/becky/gesture03.jan"}},
    {"anims/jasper/", {"anims/jasper/talk_calm.jan", "anims/jasper/talk_calm.jan", "anims/jasper/psycoop_dance.jan", "anims/jasper/talk_angry.jan", "anims/jasper/psycoop_laugh.jan", "anims/jasper/psycoop_cower.jan", "anims/jasper/psycoop_follow.jan", "anims/jasper/talk_calm.jan"}},
    {"anims/denmother/", {"anims/denmother/combat_talkidle.jan", "anims/denmother/dm_backflip.jan", "anims/denmother/psycoop_dance.jan", "anims/denmother/talk1.jan", "anims/denmother/psycoop_laugh.jan", "anims/denmother/psycoop_cower.jan", "anims/denmother/psycoop_follow.jan", "anims/denmother/talk2.jan"}},
    {"anims/rainbow_squirts/", {"anims/rainbow_squirts/rnbwsqrt_talk.jan", "anims/rainbow_squirts/rnbwsqrt_jump_a.jan", "anims/rainbow_squirts/psycoop_dance.jan", "anims/rainbow_squirts/snipe.jan", "anims/rainbow_squirts/psycoop_laugh.jan", "anims/rainbow_squirts/psycoop_cower.jan", "anims/rainbow_squirts/psycoop_follow.jan", "anims/rainbow_squirts/rnbwsqrt_talk.jan"}},
    {"anims/ultracoach/", {"anims/ultracoach/ultracoachspeak1.jan", "anims/ultracoach/ultracoachpowerup_loop.jan", "anims/ultracoach/psycoop_dance.jan", "anims/ultracoach/kungfuposeb.jan", "anims/ultracoach/psycoop_laugh.jan", "anims/ultracoach/psycoop_cower.jan", "anims/ultracoach/psycoop_follow.jan", "anims/ultracoach/ultracoachspeak1.jan"}},
    {"anims/razdad/", {"anims/razdad/evildad_talk.jan", "anims/razdad/evildad_juggle_loop.jan", "anims/razdad/evildadcartwheel_loop.jan", "anims/razdad/evildad_juggle_throw.jan", "anims/razdad/evildad_talka.jan", "anims/razdad/evildad_unfold.jan", "anims/razdad/psycoop_follow.jan", "anims/razdad/evildad_talkb.jan"}},
    {"anims/streetpainters/", {"anims/streetpainters/gesture01.jan", "anims/streetpainters/gesture03.jan", "anims/streetpainters/psycoop_dance.jan", "anims/streetpainters/gesture06.jan", "anims/streetpainters/psycoop_laugh.jan", "anims/streetpainters/psycoop_cower.jan", "anims/streetpainters/psycoop_follow.jan", "anims/streetpainters/gesture07.jan"}},
    {"anims/ww_pieces/", {"anims/ww_pieces/talk1.jan", "anims/ww_pieces/hop.jan", "anims/ww_pieces/hop.jan", "anims/ww_pieces/fight_loop.jan", "anims/ww_pieces/talk.jan", "anims/ww_pieces/wobble.jan", "anims/ww_pieces/talk2.jan", "anims/ww_pieces/talk3.jan"}},
    {"anims/phantom/", {"anims/phantom/blocklight_start.jan", "anims/phantom/phantomactivate.jan", "anims/phantom/psycoop_dance.jan", "anims/phantom/phantomattack.jan", "anims/phantom/psycoop_laugh.jan", "anims/phantom/psycoop_cower.jan", "anims/phantom/psycoop_follow.jan", "anims/phantom/blocklight_end.jan"}},
    {"anims/pokeylope/", {"anims/pokeylope/approach.jan", "anims/pokeylope/cake_reaction.jan", "anims/pokeylope/tk_fail.jan", "anims/pokeylope/pokeylope_chewing.jan", "anims/pokeylope/cake_reaction.jan", "anims/pokeylope/pokeylope_flail.jan", "anims/pokeylope/approach.jan", "anims/pokeylope/kissedbyshegor.jan"}},
    {"anims/lungfish_citizens/lfcmini", {"anims/lungfish_citizens/lfcmini_talk2.jan", "anims/lungfish_citizens/lfcmini_freedom.jan", "anims/lungfish_citizens/lfcmini_run.jan", "anims/lungfish_citizens/lfcmini_talk.jan", "anims/lungfish_citizens/lfcmini_talk2.jan", "anims/lungfish_citizens/lfcmini_freedom.jan", "anims/lungfish_citizens/psycoop_mini_follow.jan", "anims/lungfish_citizens/lfcmini_freedom.jan"}},
    {"anims/megacensor/", {"anims/megacensor/idle.jan", "anims/megacensor/laugh.jan", "anims/megacensor/rip.jan", "anims/megacensor/rage.jan", "anims/megacensor/laugh.jan", "anims/megacensor/rage.jan", "anims/megacensor/psycoop_follow.jan", "anims/megacensor/laugh.jan"}},
    {"anims/bull/", {"anims/bull/wave.jan", "anims/bull/rearup.jan", "anims/bull/hoofing.jan", "anims/bull/hoofing.jan", "anims/bull/hindlegstand.jan", "anims/bull/dazed.jan", "anims/bull/gettingspeared.jan", "anims/bull/hindlegstand.jan"}},
    {"anims/lungfish/", {"anims/lungfish/blowair.jan", "anims/lungfish/lungfish_shake_out.jan", "anims/lungfish/swim.jan", "anims/lungfish/lungfishb_roar.jan", "anims/lungfish/blowair.jan", "anims/lungfish/lungfish_smdam.jan", "anims/lungfish/lungfishwalk.jan", "anims/lungfish/lungfish_shake_out.jan"}},
    {"anims/matador/", {"anims/matador/matador_talk.jan", "anims/matador/capetwirl_appear.jan", "anims/matador/psycoop_dance.jan", "anims/matador/matador_a_sweepcapeslash.jan", "anims/matador/psycoop_laugh.jan", "anims/matador/psycoop_cower.jan", "anims/matador/psycoop_follow.jan", "anims/matador/matador_talk.jan"}},
    {"anims/milladancers/", {"anims/milladancers/dancer_cheering.jan", "anims/milladancers/dancer_cheering_extended.jan", "anims/milladancers/dancer_dee_lite_dance_loop.jan", "anims/milladancers/dancer_bubble_taunt.jan", "anims/milladancers/psycoop_laugh.jan", "anims/milladancers/psycoop_cower.jan", "anims/milladancers/psycoop_follow.jan", "anims/milladancers/dancer_cheering_extended.jan"}},
    {"anims/flamencodancer/", {"anims/flamencodancer/fldancer_throwrose.jan", "anims/flamencodancer/cheerleader_cheer.jan", "anims/flamencodancer/fldancer_dance.jan", "anims/flamencodancer/fldancer_dance.jan", "anims/flamencodancer/cheerleader_cheer.jan", "anims/flamencodancer/lampita_cry.jan", "anims/flamencodancer/psycoop_follow.jan", "anims/flamencodancer/cheerleader_cheer.jan"}},
    {"anims/thistles/", {"anims/thistles/thistletalk.jan", "anims/thistles/act2_loop.jan", "anims/thistles/act1_loop.jan", "anims/thistles/thistlebasicmelee.jan", "anims/thistles/thistletalk.jan", "anims/thistles/confusionreaction.jan", "anims/thistles/psycoop_follow.jan", "anims/thistles/act3_loop.jan"}},
    {"anims/flowers/", {"anims/flowers/flowtalk.jan", "anims/flowers/act2_loop.jan", "anims/flowers/flowdance2.jan", "anims/flowers/flowerfirestarting.jan", "anims/flowers/flowtalk2.jan", "anims/flowers/flowerflinch.jan", "anims/flowers/psycoop_follow.jan", "anims/flowers/act3_loop.jan"}},
    {"anims/lobato/", {"anims/lobato/talk1.jan", "anims/lobato/talk2.jan", "anims/lobato/psycoop_dance.jan", "anims/lobato/lobatotauntedbyshegor.jan", "anims/lobato/psycoop_laugh.jan", "anims/lobato/psycoop_cower.jan", "anims/lobato/psycoop_follow.jan", "anims/lobato/talk2.jan"}},
    {"anims/butcher/", {"anims/butcher/talk.jan", "anims/butcher/butcher_bellylaugh.jan", "anims/butcher/psycoop_dance.jan", "anims/butcher/stomp.jan", "anims/butcher/butcher_bellylaugh.jan", "anims/butcher/psycoop_cower.jan", "anims/butcher/psycoop_follow.jan", "anims/butcher/butcher_bellylaugh.jan"}},
    {"anims/censor1l/", {"anims/censor1l/inspection_rt.jan", "anims/censor1l/jumpup_loop.jan", "anims/censor1l/kamikazespin.jan", "anims/censor1l/scold.jan", "anims/censor1l/psycoop_laugh.jan", "anims/censor1l/psycoop_cower.jan", "anims/censor1l/psycoop_follow.jan", "anims/censor1l/receiveorders.jan"}},
    {"anims/censor2l/", {"anims/censor2l/giveordersinspect.jan", "anims/censor2l/inspection1.jan", "anims/censor2l/clipboardsweep.jan", "anims/censor2l/shoot_attack.jan", "anims/censor2l/psycoop_laugh.jan", "anims/censor2l/psycoop_cower.jan", "anims/censor2l/psycoop_follow.jan", "anims/censor2l/clipboardsweep.jan"}},
    {"anims/knifethrower/", {"anims/knifethrower/scratch_head_idle.jan", "anims/knifethrower/kickattack.jan", "anims/knifethrower/psycoop_dance.jan", "anims/knifethrower/attack.jan", "anims/knifethrower/psycoop_laugh.jan", "anims/knifethrower/psycoop_cower.jan", "anims/knifethrower/psycoop_follow.jan", "anims/knifethrower/coughupsword.jan"}},
    {"anims/bunnydemon/", {"anims/bunnydemon/taunt.jan", "anims/bunnydemon/airspin_loop.jan", "anims/bunnydemon/airspin_loop.jan", "anims/bunnydemon/taunt.jan", "anims/bunnydemon/hityourself_loop.jan", "anims/bunnydemon/confusion.jan", "anims/bunnydemon/spawn.jan", "anims/bunnydemon/taunt.jan"}},
    {"anims/bear/", {"anims/bear/swipeup.jan", "anims/bear/swipeup.jan", "anims/bear/tk_loop.jan", "anims/bear/meleeattack1.jan", "anims/bear/exhausted_loop.jan", "anims/bear/flinch.jan", "anims/bear/run.jan", "anims/bear/swipeup.jan"}},
    {"anims/cougar/", {"anims/cougar/idle.jan", "anims/cougar/tk_loop.jan", "anims/cougar/confusion.jan", "anims/cougar/attack.jan", "anims/cougar/tk_loop.jan", "anims/cougar/confusion.jan", "anims/cougar/walk.jan", "anims/cougar/idle.jan"}},
    {"anims/squirrel/", {"anims/squirrel/sq_sit_to_stand.jan", "anims/squirrel/squirrel_admireacorn.jan", "anims/squirrel/treeclimb.jan", "anims/squirrel/punch_reaction.jan", "anims/squirrel/eatnut.jan", "anims/squirrel/confusion.jan", "anims/squirrel/sq_run.jan", "anims/squirrel/eatnut.jan"}},
    {"anims/salamander/", {"anims/salamander/idle.jan", "anims/salamander/run.jan", "anims/salamander/swim.jan", "anims/salamander/run.jan", "anims/salamander/swim.jan", "anims/salamander/swim.jan", "anims/salamander/walk.jan", "anims/salamander/idle.jan"}},
    {"anims/hounds/", {"anims/hounds/invisiblereaction.jan", "anims/hounds/tk.jan", "anims/hounds/attackself.jan", "anims/hounds/houndattack.jan", "anims/hounds/fireblast_loop.jan", "anims/hounds/hounddamagefront.jan", "anims/hounds/houndrun.jan", "anims/hounds/houndidle.jan"}},
    {"anims/puppies/", {"anims/puppies/puppieslick.jan", "anims/puppies/jumpon.jan", "anims/puppies/puppiesprance.jan", "anims/puppies/firestarting.jan", "anims/puppies/tk.jan", "anims/puppies/flinch.jan", "anims/puppies/puppiesprance.jan", "anims/puppies/puppieslick.jan"}},
    {"anims/harpies/", {"anims/harpies/harpiesscreamloop.jan", "anims/harpies/harpiesflying.jan", "anims/harpies/confusion.jan", "anims/harpies/harpiesflyingshreiking.jan", "anims/harpies/harpiesscreamloop.jan", "anims/harpies/harpiesscreamprep.jan", "anims/harpies/harpyflying.jan", "anims/harpies/harpiesscreamloop.jan"}},
    {"anims/birdies/", {"anims/birdies/flyingchirping.jan", "anims/birdies/flyingchirping.jan", "anims/birdies/flying.jan", "anims/birdies/firestarting.jan", "anims/birdies/flyingchirping.jan", "anims/birdies/flinch.jan", "anims/birdies/flying.jan", "anims/birdies/flyingchirping.jan"}},
    {"anims/ww_walkingcannon/", {"anims/ww_walkingcannon/invisiblereaction.jan", "anims/ww_walkingcannon/shoot.jan", "anims/ww_walkingcannon/confusion.jan", "anims/ww_walkingcannon/standshoot.jan", "anims/ww_walkingcannon/tk_loop.jan", "anims/ww_walkingcannon/retreat.jan", "anims/ww_walkingcannon/walk.jan", "anims/ww_walkingcannon/shoot.jan"}},
    {"anims/demon/", {"anims/demon/demon_arms_out.jan", "anims/demon/demon_rise.jan", "anims/demon/demon_shock.jan", "anims/demon/demon_attack_arms.jan", "anims/demon/demon_breathe_arms.jan", "anims/demon/censor_take_damage_arms.jan", "anims/demon/demon_walk_arms.jan", "anims/demon/demon_arms_out.jan"}},
    {"anims/as_rat/", {"anims/as_rat/idle.jan", "anims/as_rat/tk.jan", "anims/as_rat/confusion.jan", "anims/as_rat/explode.jan", "anims/as_rat/tk.jan", "anims/as_rat/confusion.jan", "anims/as_rat/run.jan", "anims/as_rat/idle.jan"}},
    {"anims/meatcircus_bunny/", {"anims/meatcircus_bunny/eartwitch_idle.jan", "anims/meatcircus_bunny/jump.jan", "anims/meatcircus_bunny/bunnyfly_loop.jan", "anims/meatcircus_bunny/alert_idle.jan", "anims/meatcircus_bunny/eartwitch_idle.jan", "anims/meatcircus_bunny/confusion.jan", "anims/meatcircus_bunny/jump.jan", "anims/meatcircus_bunny/eartwitch_idle.jan"}},
    {"anims/seagull/", {"anims/seagull/lookaround02.jan", "anims/seagull/fly.jan", "anims/seagull/confusion_loop.jan", "anims/seagull/peckfish.jan", "anims/seagull/lookaround01.jan", "anims/seagull/tk.jan", "anims/seagull/walk.jan", "anims/seagull/lookaround02.jan"}},
    {"anims/crows/", {"anims/crows/lookaround.jan", "anims/crows/stand_flap.jan", "anims/crows/hop.jan", "anims/crows/peckingground.jan", "anims/crows/jarfascination.jan", "anims/crows/alarmed.jan", "anims/crows/fly_loop.jan", "anims/crows/stand_flap.jan"}},
    {"anims/lungfish_citizens/zealot", {"anims/lungfish_citizens/zealot_pointl.jan", "anims/lungfish_citizens/zealot_jump.jan", "anims/lungfish_citizens/zealot_levitate_flycycle.jan", "anims/lungfish_citizens/zealot_pointr.jan", "anims/lungfish_citizens/talkidle1_loop.jan", "anims/lungfish_citizens/backaway1.jan", "anims/lungfish_citizens/psycoop_male_follow.jan", "anims/lungfish_citizens/zealot_talk.jan"}},
    {"anims/lungfish_citizens/psycoop_woman", {"anims/lungfish_citizens/psycoop_woman_point.jan", "anims/lungfish_citizens/psycoop_woman_jump.jan", "anims/lungfish_citizens/psycoop_woman_jump.jan", "anims/lungfish_citizens/psycoop_woman_point.jan", "anims/lungfish_citizens/psycoop_woman_talk.jan", "anims/lungfish_citizens/lfc_tumble_woman.jan", "anims/lungfish_citizens/psycoop_woman_follow.jan", "anims/lungfish_citizens/psycoop_woman_talk.jan"}},
};

inline constexpr EmoteCueRow kEmoteCueRows[] = {
    {"RA", {"GLRA042RA@commonfx", "GLRA067RA@commonvoice", "MIAB007RA@mivoice", "BBAP008RA@bbvoice", "GLRA064RA@commonvoice", "BVWS002RA@bvvoice", "BBBI119RA@bbvoice", "CAEM004RA@cavoice"}},
    {"LI", {"CALD002LI@cavoice", "CALK010LI@cavoice", "", "CALP008LI@cavoice", "ASLV017LI@asvoice", "ASAP004LI@asvoice", "ASAP004LI@asvoice", "ASCA073LI@asvoice"}},
    // Dogen's dance uses a nonverbal laugh. His help line is a distressed reaction.
    {"DO", {"CAAW003DO@cavoice", "BBBI603DO@bbvoice", "GLGO003DO@commonvoice", "CAGL004DO@cavoice", "GLGO003DO@commonvoice", "BBBI602DO@bbvoice", "CAAW008DO@cavoice", "BBBI122DO@bbvoice"}},
    {"SA", {"SAIN001SA@savoice", "CASE007SA@cavoice", "SAIN017SA@savoice", "ASCA012SA@asvoice", "ASCA063SA@asvoice", "SAAK018SA@savoice", "ASAP010SA@asvoice", "SAFH002SA@savoice"}},
    {"MI", {"MITU106MI@mivoice", "MINO011MI@mivoice", "MITU098MI@mivoice", "MINO003MI@mivoice", "ASCA057MI@asvoice", "MINO042MI@mivoice", "MITU204MI@mivoice", "MINO025MI@mivoice"}},
    {"FO", {"CAIY000FO@cavoice", "CAKR000FO@cavoice", "TambourineTrampoline@mifx", "CAKK007FO@cavoice", "ASBQ002FO@asvoice", "CAFV000FO@cavoice", "CAGA014FO@cavoice", "CAKX001FO@cavoice"}},
    {"CO", {"BBBI084CO@bbvoice", "LOAJ027CO@lovoice", "BBBI141CO@bbvoice", "BBAB015CO@bbvoice", "BBAD036CO@bbvoice", "LOAJ016CO@lovoice", "BBAC030CO@bbvoice", "BBBO097CO@bbvoice"}},
    {"BO", {"", "ASAY015BO@asvoice", "", "ASBR181BO@asvoice", "ASBR188BO@asvoice", "ASBR185BO@asvoice", "", "ASBR121BO@asvoice"}},
    {"BZ", {"CADN000BZ@cavoice", "BBBK200BZ@bbvoice", "", "CAHE008BZ@cavoice", "CAHE000BZ@cavoice", "GLGO015BZ@commonvoice", "", "Applause@thfx"}},
    {"SH", {"", "ASLS023SH@asvoice", "ASLB002SH@asvoice", "ASUP012SH@asvoice", "ASLB007SH@asvoice", "ASUP005SH@asvoice", "", "ASSI001SH@asvoice"}},
    {"LO", {"ASAI000LO@asvoice", "ASAI009LO@asvoice", "ASLV020LO@asvoice", "ASAI002LO@asvoice", "ASAI009LO@asvoice", "ASAO001LO@asvoice", "", "ASLS024LO@asvoice"}},
    {"GM", {"MMAB068GM@mmvoice", "MMAL023GM@mmvoice", "", "MMAF009GM@mmvoice", "MMAL010GM@mmvoice", "MMAD002GM@mmvoice", "MMAF010GM@mmvoice", "MMAB011GM@mmvoice"}},
    {"GL", {"ASGT006GL@asvoice", "GLGO026GL@commonvoice", "ASBM000GL@asvoice", "ASGT008GL@asvoice", "GLGO026GL@commonvoice", "ASGD013GL@asvoice", "ASCA033GL@asvoice", "ASGD001GL@asvoice"}},
    {"FR", {"ASWV001FR@asvoice", "WWBT009FR@wwvoice", "", "WWBT007FR@wwvoice", "WWBF015FR@wwvoice", "ASFD011FR@asvoice", "WWBT009FR@wwvoice", "Applause@thfx"}},
    {"CH", {"CABG011CH@cavoice", "CABG013CH@cavoice", "MIAB006CH@mivoice", "CABG011CH@cavoice", "GLGO014CH@commonvoice", "CAMI015CH@cavoice", "", "CABG013CH@cavoice"}},
    {"BN", {"BBAG000BN@bbvoice", "CAHE018BN@cavoice", "", "CAHE018BN@cavoice", "CAHE010BN@cavoice", "CAIC003BN@cavoice", "CACQ014BN@cavoice", "CAHE016BN@cavoice"}},
    {"MF", {"CAHA003MF@cavoice", "GLGO008MF@commonvoice", "GLGO008MF@commonvoice", "", "GLGO008MF@commonvoice", "CAHA000MF@cavoice", "", "GLGO008MF@commonvoice"}},
    {"MH", {"", "GLGO007MH@commonvoice", "GLGO007MH@commonvoice", "CAGR001MH@cavoice", "GLGO007MH@commonvoice", "", "", "Applause@thfx"}},
    {"PH", {"CACD089PH@cavoice", "CACH103PH@cavoice", "CACG099PH@cavoice", "CAGN000PH@cavoice", "GLGO018PH@commonvoice", "CACC088PH@cavoice", "CACI114PH@cavoice", "CABX045PH@cavoice"}},
    {"QU", {"CAGC019QU@cavoice", "CACM135QU@cavoice", "CABR014QU@cavoice", "CAGN001QU@cavoice", "LaughTrack@thfx", "", "CABZ066QU@cavoice", "CABU027QU@cavoice"}},
    {"VE", {"CACO001VE@cavoice", "CABA060VE@cavoice", "TambourineTrampoline@mifx", "BBAA000VE@bbvoice", "GLGO000VE@commonvoice", "", "", "CABA063VE@cavoice"}},
    {"MA", {"BVAG007MA@bvvoice", "BVAG006MA@bvvoice", "", "BVAG008MA@bvvoice", "", "BVAG010MA@bvvoice", "", ""}},
    {"NP", {"ASFD002NP@asvoice", "ASFI022NP@asvoice", "", "ASFI012NP@asvoice", "ASFI010NP@asvoice", "WWBF003NP@wwvoice", "ASFI021NP@asvoice", "WWBS000NP@wwvoice"}},
    {"OL", {"MCAD003OL@mcvoice", "MCAS001OL@mcvoice", "MCAS001OL@mcvoice", "", "MCVI002OL@mcvoice", "MCAB009OL@mcvoice", "MCAA002OL@mcvoice", "MCAP000OL@mcvoice"}},
    {"CB", {"BVCI000CB@bvvoice", "", "", "BVAE018CB@bvvoice", "BVAE000CB@bvvoice", "", "", ""}},
    {"BU", {"", "MCAJ005BU@mcvoice", "MCFU022BU@mcvoice", "MCAM011BU@mcvoice", "MCAJ005BU@mcvoice", "MCAJ001BU@mcvoice", "MCAE001BU@mcvoice", ""}},
    {"CF", {"MIAC003CF@mivoice", "BBBO091CF@bbvoice", "MIAB001CF@mivoice", "CADH002CF@cavoice", "GLGO011CF@commonvoice", "", "", "CAMG050CF@cavoice"}},
    {"EL", {"", "GLGO002EL@commonvoice", "GLGO002EL@commonvoice", "BBBM040EL@bbvoice", "GLGO002EL@commonvoice", "CAQZ007EL@cavoice", "CAAX043EL@cavoice", "CAAE041EL@cavoice"}},
    {"EF", {"", "CAJR008EF@cavoice", "MIAB003EF@mivoice", "MIAB003EF@mivoice", "GLGO017EF@commonvoice", "BBAD035EF@bbvoice", "", "CABH020EF@cavoice"}},
    {"LF", {"LLLV001LF@llvoice", "", "", "LLBF002LF@llvoice", "ASAH008LF@asvoice", "ASAH000LF@asvoice", "CALI006LF@cavoice", ""}},
    {"NI", {"", "CAQQ010NI@cavoice", "GLGO001NI@commonvoice", "CAQN002NI@cavoice", "GLGO001NI@commonvoice", "CAQZ025NI@cavoice", "", "CAQZ030NI@cavoice"}},
    {"JT", {"CAHQ000JT@cavoice", "BBBM029JT@bbvoice", "CAHQ002JT@cavoice", "CAPV014JT@cavoice", "CAHP005JT@cavoice", "BBBM020JT@bbvoice", "", "CAHQ003JT@cavoice"}},
    {"KI", {"", "CAQZ023KI@cavoice", "GLGO005KI@commonvoice", "CAQZ023KI@cavoice", "GLGO005KI@commonvoice", "", "", "GLGO005KI@commonvoice"}},
    {"FA", {"CAQZ024FA@cavoice", "GLGO006FA@commonvoice", "GLGO006FA@commonvoice", "CACO003FA@cavoice", "GLGO006FA@commonvoice", "CAIN000FA@cavoice", "", "GLGO006FA@commonvoice"}},
    {"CM", {"MIAC004CM@mivoice", "CABL063CM@cavoice", "MIAB008CM@mivoice", "CADH001CM@cavoice", "BBBO086CM@bbvoice", "MIQZ010CM@mivoice", "", "CAMF006CM@cavoice"}},
    {"TI", {"", "", "", "BVTR004TI@bvvoice", "", "", "", ""}},
    {"DR", {"", "", "", "BVDI001DR@bvvoice", "", "", "", ""}},
    {"EA", {"BVEI000EA@bvvoice", "BVEI001EA@bvvoice", "", "", "", "", "", ""}},
    {"ED", {"ASAW001ED@asvoice", "ASBV002ED@asvoice", "ASCA019ED@asvoice", "BVWW008ED@bvvoice", "ASBV006ED@asvoice", "BVED002ED@bvvoice", "", "ASET030ED@asvoice"}},
    {"CR", {"ASCD001CR@asvoice", "ASCD028CR@asvoice", "", "ASCD021CR@asvoice", "ASII005CR@asvoice", "", "", "ASCR002CR@asvoice"}},
    {"BE", {"THBS000BE@thvoice", "", "THCN011BE@thvoice", "THSD049BE@thvoice", "THAB003BE@thvoice", "THSD045BE@thvoice", "THSD077BE@thvoice", "THBS002BE@thvoice"}},
    {"JA", {"", "THBU002JA@thvoice", "", "THBR008JA@thvoice", "THBR000JA@thvoice", "THBR019JA@thvoice", "", "THBU003JA@thvoice"}},
    {"PT", {"THBN005PT@thvoice", "", "THBV001PT@thvoice", "THBN002PT@thvoice", "THBN007PT@thvoice", "THBN009PT@thvoice", "", "THBN011PT@thvoice"}},
    {"DM", {"MMAP000DM@mmvoice", "", "", "MMAP039DM@mmvoice", "MMAP012DM@mmvoice", "", "MMAP020DM@mmvoice", "MMAP033DM@mmvoice"}},
    {"RS", {"MMAG000RS@mmvoice", "", "", "MMAQ000RS@mmvoice", "MMAM005RS@mmvoice", "MMAG003RS@mmvoice", "", ""}},
    {"EV", {"MCAL013EV@mcvoice", "", "", "MCAM004EV@mcvoice", "MCAM012EV@mcvoice", "MCFU014EV@mcvoice", "MCFU021EV@mcvoice", "MCAL012EV@mcvoice"}},
    {"BD", {"", "", "", "", "", "", "", ""}},
    {"KN", {"", "WWAT003KN@wwvoice", "WWBD001KN@wwvoice", "WWBD000KN@wwvoice", "WWBD000KN@wwvoice", "WWBD002KN@wwvoice", "WWAQ004KN@wwvoice", "WWBZ009KN@wwvoice"}},
    {"MP", {"", "YouWin", "", "CAGC004MP@cavoice", "GLGO004MP@commonvoice", "CAGX001MP@cavoice", "", "CABH021MP@cavoice"}},
    {"CP", {"MIAB002CP@mivoice", "GLGO013CP@commonvoice", "MIAB002CP@mivoice", "BBBM017CP@bbvoice", "GLGO013CP@commonvoice", "", "", "CAPQ004CP@cavoice"}},
    {"CL", {"BVCO004CL@bvvoice", "BVCO060CL@bvvoice", "BVCO076CL@bvvoice", "BVCO018CL@bvvoice", "", "", "", "BVCO067CL@bvvoice"}},
    {"SB", {"BVST061SB@bvvoice", "BVST007SB@bvvoice", "BVST043SB@bvvoice", "BVST016SB@bvvoice", "", "", "BVST003SB@bvvoice", "BVST018SB@bvvoice"}},
    {"DA", {"BVDA052DA@bvvoice", "BVDA048DA@bvvoice", "", "BVDA060DA@bvvoice", "BVDA015DA@bvvoice", "BVDA066DA@bvvoice", "BVDA006DA@bvvoice", "BVDA048DA@bvvoice"}},
    {"LA", {"", "BVCH003LA@bvvoice", "BVCH020LA@bvvoice", "BVCH024LA@bvvoice", "BVCH005LA@bvvoice", "BVOT001LA@bvvoice", "BVCH006LA@bvvoice", "BVCH009LA@bvvoice"}},
    {"PL", {"ASAA001PL@asvoice", "ASAA013PL@asvoice", "ASBH002PL@asvoice", "ASAA014PL@asvoice", "ASAH009PL@asvoice", "ASAA000PL@asvoice", "ASSH013PL@asvoice", "ASAA013PL@asvoice"}},
    {"DN", {"MIDD008DN@mivoice", "MIDD001DN@mivoice", "MIDD021DN@mivoice", "MIDD010DN@mivoice", "MIDD002DN@mivoice", "MIDD020DN@mivoice", "MIDD005DN@mivoice", "MIDD003DN@mivoice"}},
    {"LC", {"", "LOCP005LC@lovoice", "", "LOCP036LC@lovoice", "", "LOCP006LC@lovoice", "", "LOCP029LC@lovoice"}},
    {"LP", {"LOIN001LP@lovoice", "LOIN005LP@lovoice", "", "", "", "LOIN007LP@lovoice", "", "LOIN005LP@lovoice"}},
    {"LY", {"LOIN002LY@lovoice", "", "", "", "", "LOIN006LY@lovoice", "", ""}},
    {"HT", {"", "THAK010HT@thvoice", "", "THAL007HT@thvoice", "THAJ007HT@thvoice", "THAU003HT@thvoice", "", "THAL007HT@thvoice"}},
    {"HF", {"THAZ002HF@thvoice", "THSD034HF@thvoice", "THSD068HF@thvoice", "", "THSD039HF@thvoice", "THAX001HF@thvoice", "", "THSD067HF@thvoice"}},
    {"SN", {"", "WWBC003SN@wwvoice", "", "WWAO001SN@wwvoice", "", "WWAP000SN@wwvoice", "WWAQ000SN@wwvoice", "WWBC003SN@wwvoice"}},
    {"CN", {"", "WWAX002CN@wwvoice", "WWAX002CN@wwvoice", "WWAF001CN@wwvoice", "WWAR010CN@wwvoice", "WWAR004CN@wwvoice", "WWAK002CN@wwvoice", "WWAX002CN@wwvoice"}},
    {"MM", {"", "WWAS004MM@wwvoice", "", "", "", "", "", ""}},
    {"SD", {"", "WWAW002SD@wwvoice", "", "WWBS005SD@wwvoice", "WWAV002SD@wwvoice", "WWBA004SD@wwvoice", "", ""}},
};

// Character-specific sounds override the speaker defaults. Non-speaking characters use
// their own effects, and individual slots can select a better-fitting voice line.
inline constexpr EmoteSoundRow kEmoteSoundRows[] = {
    {"boyd", "asvoice", {"ASBR122BO", "", "", "", "", "", "ASBR121BO", "ASBR197BO"}},
    {"pokeylope", "asvoice", {"", "", "", "ASBH004PL", "", "", "", ""}},
    {"elton", "cavoice", {"", "", "", "", "", "", "CAQT001EF", ""}},
    {"censor", "commonmentalfx|commonmenfxmem", {"CensorPatrol", "censor_no2", "CensorGeronimo", "censor_no1", "CensorRecovery", "CensorConfused", "CensorAlert", "censor_no5"}},
    {"burlycensor", "commonmentalfx|commonmenfxmem", {"BurlyCensorPatrol", "BurlyCensorJumpUp", "BurlyCensorLifted", "BurlyCensorNo", "BurlyCensorRecovery", "BurlyCensorConfused", "BurlyCensorPatrol", "BurlyCensorRecovery"}},
    {"bigcensor", "commonmentalfx|commonmenfxmem", {"CensorAlert", "censor_no3", "CensorSonicAttack", "censor_no1", "CensorRecovery", "Censor2L_Damage", "CensorPatrol", "censor_no2"}},
    {"bombcensor", "commonmentalfx|commonmenfxmem", {"SuicideCensorChase", "SuicideCensorScream", "SuicideCensorWindup", "SuicideCensorChase", "SuicideCensorScream", "SuicideCensorWindup", "SuicideCensorChase", "SuicideCensorScream"}},
    {"bear", "cafx", {"BearIdle", "BearAlert", "BearTKWindup", "BearWindup", "BearIdle", "BearDamaged", "BearAlert", "BearIdle"}},
    {"cougar", "cafx", {"CougarIdle", "CougarAlert", "CougarPKWindup", "CougarWindup", "CougarIdle", "CougarDamaged", "CougarAlert", "CougarIdle"}},
    {"elodio", "bvfx|bvmafx", {"Bull_Grunting", "BullIn", "BullHoofScrape", "BullHoofScrape", "Bull_ConfusionRecover", "BullDamaged", "BullLaunch", "Bull_Grunting"}},
    {"megacensor", "safx", {"MegaCensor_No", "MegaCensor_Laf", "MegaCensorStamp", "MegaCensor_No", "MegaCensor_Laf", "MegaCensorBoilPop", "MegaCensorFootFall", "MegaCensorStamp"}},
    {"squirrel", "cafx|cafxmem", {"SquirrelIdle", "SquirrelContent", "SquirrelContent", "SquirrelPissed", "SquirrelContent", "SquirrelPissed", "SquirrelIdle", "SquirrelContent"}},
    {"salamander", "", {"WaterSplash", "WaterSplashOut", "WaterSplash", "WaterSplashOut", "DoubleJumpBubble", "DoubleJumpBubble", "WaterSplash", "WaterSplashOut"}},
    {"hellhound", "thfx", {"HellhoundAlert", "HellhoundAlert", "HellhoundCharge", "HellhoundCharge", "HellhoundAlert", "HellhoundDamage", "HellhoundCharge", "HellhoundAlert"}},
    {"harpy", "thfx", {"HarpyWingFlap", "HarpyWingFlap", "HarpyWingFlap", "HarpyYank", "HarpyYank", "HarpyDamaged", "HarpyWingFlap", "HarpyWingFlap"}},
    {"cannon", "wwfx", {"SnailCannonUp", "SnailCannonShoot", "SnailCannonFreakOut", "SnailCannonFuse", "SnailCannonUp", "SnailCannonRetreat", "SnailCannonFS", "SnailCannonShoot"}},
    {"nightmare", "commonmentalfx|commonmenfxmem", {"DemonIdle", "DemonSacrificeSuccess", "DemonArmSwipe", "DemonSwipe", "DemonIdle", "DemonDamage", "DemonIdle", "DemonSacrificeSuccess"}},
    {"rat", "asfx|asfxmem", {"ConfusionRatIdle", "ConfusionRatIdle", "ConfusionRatGas", "ConfusionRatWindup", "ConfusionRatIdle", "ConfusionRatWindup", "ConfusionRatFS", "ConfusionRatIdle"}},
    {"rabbit", "nifx", {"BunnyHop", "BunnyHop", "BunnyHop", "BunnyHop", "BunnyHop", "BunnyHop", "BunnyHop", "BunnyHop"}},
    {"seagull", "cafx", {"SeagullIdle", "SeagullIdle", "SeagullWingFlap", "SeagullIdle", "SeagullIdle", "SeagullIdle", "SeagullWingFlap", "SeagullWingFlap"}},
    {"crow", "asfx", {"CrowAngry", "CrowsFlyaway", "CrowsFlyaway", "CrowAngry", "CrowAngry", "CrowAngry", "CrowsFlyaway", "CrowsFlyaway"}},
    {"demonbunny", "mcfx", {"DemonBunnySpawn", "DemonBunnyTK", "DemonBunnyTK", "DemonBunnyAttack", "DemonBunnySpawn", "DemonBunnyConfusion", "DemonBunnySpawn", "DemonBunnyTK"}},
};

// What anyone else plays for an emote they have no line for
inline constexpr std::string_view kSharedEmoteSounds[8] = {
    "LungfishWhistle", "YouWin", "TambourineTrampoline@mifx", "Negative",
    "LaughTrack@thfx", "AlertDefault", "LungfishWhistle", "Applause@thfx",
};

// Ticks an emote stays on screen. Most gestures fit in about two seconds.
inline constexpr int emote_anim_ticks(std::string_view anim) {
    // Native .jan lengths are the little-endian u16 at byte 10, in 30 Hz frames.
    // Allow longer gestures to finish. IsSkelAnimDone can still end them early.
    if (anim == "anims/dartnew/idle_bowandwave.jan") return 323;
    if (anim == "anims/milla/milla_psi_confusion.jan") return 163;
    if (anim == "anims/dartnew/victorydance.jan") return 178;
    if (anim == "anims/dogen/treemad.jan") return 269;
    if (anim == "anims/dogen/cower1.jan") return 199;
    if (anim == "anims/dogen/celebrate.jan") return 91;
    if (anim == "anims/bobby/a_taunt02.jan") return 106;
    if (anim == "anims/bobby/a_taunt01.jan") return 141;
    if (anim == "anims/gman/signwave.jan") return 243;
    if (anim == "anims/gman/plungertrumpet.jan") return 120;
    if (anim == "anims/butcher/butcher_bellylaugh.jan") return 123;
    if (anim == "anims/flamencodancer/fldancer_dance.jan") return 234;
    if (anim == "anims/flamencodancer/cheerleader_cheer.jan") return 267;
    if (anim == "anims/flamencodancer/lampita_cry.jan") return 137;
    if (anim == "anims/milladancers/dancer_cheering_extended.jan") return 150;
    if (anim == "anims/milladancers/dancer_bubble_taunt.jan") return 190;
    // End native length overrides.
    // Retargeted waves retain the donor's frame count.
    if (anim == "anims/dogen/psycoop_wave.jan") return 323;
    if (anim == "anims/campkids/psycoop_wave.jan") return 323;
    // Retargeted camper laughs are 69 frames at 30 fps. The cower is 31 frames.
    constexpr std::string_view laugh = "/psycoop_laugh.jan";
    constexpr std::string_view cower = "/psycoop_cower.jan";
    if (anim.size() >= laugh.size() && anim.substr(anim.size() - laugh.size()) == laugh) return 69;
    if (anim.size() >= cower.size() && anim.substr(anim.size() - cower.size()) == cower) return 31;
    return 66;
}

} // namespace psycoop
