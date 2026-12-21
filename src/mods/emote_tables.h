#pragma once

// Emote Wheel lookup tables: which animation and which voice line each slot plays.
// Slots: 0 Wave, 1 Cheer, 2 Dance, 3 Taunt, 4 Laugh, 5 Help, 6 Follow, 7 GG.
//
// Cue names were matched to slots by what the line says in the game's own English string
// tables. "" means the character has no line that fits; see select_emote_voice_cue.

#include <string_view>

namespace psycoop {

struct EmoteAnimRow {
    std::string_view rig_prefix;   // Animation folder that identifies the skeleton
    std::string_view slots[8];     // "" = use the character's generic animation for that slot
};

struct EmoteCueRow {
    std::string_view speaker;      // Two-letter speaker code that ends every voice cue name
    std::string_view slots[8];     // "CUE@bank"; the bank must be loaded for the cue to be heard
};

inline constexpr EmoteAnimRow kEmoteAnimRows[] = {
    {"anims/dartnew/", {"anims/dartnew/idle_bowandwave.jan", "anims/dartnew/victory.jan", "anims/dartnew/dance01.jan", "anims/dartnew/rail_taunt_spineja_1.jan", "anims/dartnew/rail_taunt_spineja_1.jan", "anims/dartnew/cower.jan", "anims/dartnew/gesture02.jan", "anims/dartnew/victorydance.jan"}},
    {"anims/campkids/", {"anims/campkids/talk_hand_rt.jan", "anims/campkids/jumpjoy01.jan", "anims/campkids/dance01.jan", "anims/campkids/angry_phoebe.jan", "anims/campkids/laugh01.jan", "anims/campkids/cower01.jan", "anims/campkids/elka_comehere.jan", "anims/campkids/psycoop_yes.jan"}},
    {"anims/lili/", {"anims/lili/lilia_talk01.jan", "", "", "", "anims/lili/lilia_talk01.jan", "", "anims/lili/lilia_talk01.jan", ""}},
    {"anims/dogen/", {"", "", "", "", "anims/dogen/talk.jan", "anims/dogen/cower1.jan", "anims/dogen/talk_hand_rt.jan", "anims/dogen/hatadjust.jan"}},
    {"anims/sasha/", {"", "anims/sasha/sashagesture2.jan", "anims/sasha/sashagesture3.jan", "", "anims/sasha/sasha_talk.jan", "anims/sasha/gesture_concerned.jan", "anims/sasha/sashagesture2.jan", "anims/sasha/sashagesture3.jan"}},
    {"anims/milla/", {"anims/milla/milla_talk.jan", "anims/milla/milla_danceloop03.jan", "anims/milla/milla_danceloop01.jan", "", "anims/milla/milla_talk.jan", "", "anims/milla/milla_talk.jan", "anims/milla/milla_danceloop02.jan"}},
    {"anims/janitor/", {"anims/janitor/talk1.jan", "anims/janitor/a_viola_scout.jan", "", "anims/janitor/talk_brandishfistrt.jan", "anims/janitor/talk_loop.jan", "", "anims/janitor/point_janitor.jan", "anims/janitor/a_headnod_scout.jan"}},
    {"anims/coach/", {"anims/coach/coach_talk.jan", "anims/coach/yourlatesoldier.jan", "", "", "anims/coach/coach_talk.jan", "", "", "anims/coach/coach_talk.jan"}},
    // The Milkman's crate gives him more joints than Boyd, so Boyd's rows must stay below this one
    {"anims/boyd/boydmilkcrate/", {"anims/boyd/boydmilkcrate/asmi_confusion.jan", "anims/boyd/boydmilkcrate/asmi_tk.jan", "anims/boyd/boydmilkcrate/asmi_firestarting.jan", "anims/boyd/boydmilkcrate/throwcocktail.jan", "anims/boyd/boydmilkcrate/asmi_confusion.jan", "anims/boyd/boydmilkcrate/asmi_boyd_freeze.jan", "anims/boyd/boydmilkcrate/asmi_boyd_bottlethrow.jan", "anims/boyd/boydmilkcrate/asmi_firestarting.jan"}},
    {"anims/boyd/", {"", "", "", "anims/boyd/boydchalk_rant01.jan", "anims/boyd/boydchalk_talk01.jan", "", "anims/boyd/talk.jan", ""}},
    {"anims/bobby/", {"anims/bobby/psycoop_point.jan", "anims/bobby/a_taunt02.jan", "anims/bobby/a_taunt02.jan", "anims/bobby/a_taunt01.jan", "anims/bobby/a_taunt01.jan", "anims/bobby/cower.jan", "anims/bobby/psycoop_point.jan", "anims/bobby/talk_loop.jan"}},
    {"anims/shegore/", {"anims/shegore/poseb_talk1.jan", "", "", "", "", "", "anims/shegore/poseb_talk2.jan", ""}},
    {"anims/gman/", {"anims/gman/signwave.jan", "", "anims/gman/flowersguitar.jan", "", "", "", "anims/gman/signwave.jan", "anims/gman/phonetalk.jan"}},
    {"anims/gloria/", {"anims/gloria/gloriaidlewave.jan", "anims/gloria/gloriaidlebow.jan", "anims/gloria/gloriaidlebow.jan", "anims/gloria/talkangry2.jan", "anims/gloria/gloriatalka.jan", "", "anims/gloria/gloriatalkb.jan", "anims/gloria/gloriaidlebow.jan"}},
    {"anims/fred_bonaparte/", {"anims/fred_bonaparte/fred_generictalk.jan", "anims/fred_bonaparte/fred_talkconfident.jan", "anims/fred_bonaparte/bona_beingfrench.jan", "anims/fred_bonaparte/fred_shout_orders.jan", "", "anims/fred_bonaparte/fred_talkmeek.jan", "anims/fred_bonaparte/fred_shout_orders.jan", "anims/fred_bonaparte/fred_talkconfident.jan"}},
    {"anims/benny/", {"", "", "", "", "", "anims/benny/scared.jan", "anims/benny/talk.jan", ""}},
    {"anims/napoleon/", {"anims/napoleon/talk1_loop.jan", "", "anims/napoleon/talk3_loop.jan", "", "anims/napoleon/talk2_loop.jan", "", "", "anims/napoleon/talk3_loop.jan"}},
    {"anims/kid_coach/", {"anims/kid_coach/kidcoach_talka.jan", "", "", "", "", "anims/kid_coach/kidcoach_idle_scared.jan", "anims/kid_coach/kidcoach_talkb.jan", ""}},
    {"anims/luchalibre/", {"anims/luchalibre/talk1.jan", "anims/luchalibre/victory_loop.jan", "anims/luchalibre/victory_loop2.jan", "", "anims/luchalibre/talk2.jan", "", "anims/luchalibre/talk3.jan", "anims/luchalibre/armsraised.jan"}},
    {"anims/edgar_teglee/", {"anims/edgar_teglee/happylook_talk.jan", "anims/edgar_teglee/happylook.jan", "anims/edgar_teglee/happylook.jan", "", "anims/edgar_teglee/happylook_talk.jan", "anims/edgar_teglee/edgar_psiblast_reaction_standing.jan", "", "anims/edgar_teglee/happylook.jan"}},
    {"anims/orderly/", {"anims/orderly/crispin_generic_talka.jan", "", "", "", "", "", "anims/orderly/crispin_generic_talkb.jan", "anims/orderly/crispin_generic_talka.jan"}},
    {"anims/becky/", {"anims/becky/gesture01.jan", "anims/becky/gesture03.jan", "", "anims/becky/gesture04.jan", "anims/becky/gesture04.jan", "", "anims/becky/gesture02.jan", "anims/becky/gesture03.jan"}},
    {"anims/jasper/", {"anims/jasper/talk_calm.jan", "", "", "", "", "", "anims/jasper/talk_calm.jan", "anims/jasper/talk_calm.jan"}},
    {"anims/denmother/", {"anims/denmother/combat_talkidle.jan", "", "", "", "", "", "anims/denmother/combat_talkidle.jan", ""}},
    {"anims/rainbow_squirts/", {"anims/rainbow_squirts/rnbwsqrt_talk.jan", "", "", "", "", "", "anims/rainbow_squirts/rnbwsqrt_talk.jan", "anims/rainbow_squirts/rnbwsqrt_talk.jan"}},
    {"anims/ultracoach/", {"anims/ultracoach/ultracoachspeak1.jan", "anims/ultracoach/ultracoachpowerup_loop.jan", "", "", "anims/ultracoach/ultracoachspeak1.jan", "", "anims/ultracoach/ultracoachspeak1.jan", "anims/ultracoach/ultracoachspeak1.jan"}},
    {"anims/razdad/", {"anims/razdad/evildad_talk.jan", "", "anims/razdad/evildadcartwheel_loop.jan", "", "anims/razdad/evildad_talka.jan", "", "anims/razdad/evildad_talka.jan", "anims/razdad/evildad_talkb.jan"}},
    {"anims/streetpainters/", {"anims/streetpainters/gesture01.jan", "anims/streetpainters/gesture03.jan", "", "", "anims/streetpainters/gesture04.jan", "", "anims/streetpainters/gesture05.jan", "anims/streetpainters/gesture07.jan"}},
    {"anims/ww_pieces/", {"anims/ww_pieces/talk1.jan", "", "", "", "anims/ww_pieces/talk.jan", "", "anims/ww_pieces/talk2.jan", "anims/ww_pieces/talk3.jan"}},
    {"anims/phantom/", {"anims/phantom/blocklight_start.jan", "", "", "", "anims/phantom/blocklight_loop.jan", "", "anims/phantom/blocklight_start.jan", "anims/phantom/blocklight_end.jan"}},
    {"anims/pokeylope/", {"", "", "anims/pokeylope/tk_fail.jan", "", "", "", "", ""}},
    {"anims/lungfish_citizens/lfcmini", {"anims/lungfish_citizens/lfcmini_talk2.jan", "anims/lungfish_citizens/lfcmini_freedom.jan", "", "", "", "", "", "anims/lungfish_citizens/lfcmini_freedom.jan"}},
    {"anims/megacensor/", {"", "anims/megacensor/laugh.jan", "", "", "", "", "", ""}},
    {"anims/bull/", {"anims/bull/wave.jan", "", "", "", "", "", "", ""}},
    {"anims/lungfish/", {"", "", "", "anims/lungfish/lungfishb_roar.jan", "", "", "", ""}},
    {"anims/matador/", {"anims/matador/matador_talk.jan", "", "", "", "anims/matador/matador_talk.jan", "", "anims/matador/matador_talk.jan", "anims/matador/matador_talk.jan"}},
    {"anims/milladancers/", {"anims/milladancers/dancer_cheering.jan", "anims/milladancers/dancer_cheering_extended.jan", "anims/milladancers/dancer_dee_lite_dance_loop.jan", "anims/milladancers/dancer_bubble_taunt.jan", "", "", "anims/milladancers/dancer_swinging_arms_loop.jan", "anims/milladancers/dancer_groovin.jan"}},
    {"anims/flamencodancer/", {"anims/flamencodancer/fldancer_throwrose.jan", "anims/flamencodancer/cheerleader_cheer.jan", "anims/flamencodancer/fldancer_dance.jan", "", "", "anims/flamencodancer/lampita_cry.jan", "", "anims/flamencodancer/cheerleader_cheer.jan"}},
    {"anims/thistles/", {"anims/thistles/thistletalk.jan", "anims/thistles/act2_loop.jan", "anims/thistles/act1_loop.jan", "anims/thistles/thistlebasicmelee.jan", "", "anims/thistles/thistledizzy.jan", "anims/thistles/thistletalk.jan", "anims/thistles/act3_loop.jan"}},
    {"anims/flowers/", {"anims/flowers/flowtalk.jan", "anims/flowers/act2_loop.jan", "anims/flowers/flowdance2.jan", "", "anims/flowers/flowtalk2.jan", "", "anims/flowers/flowtalk.jan", "anims/flowers/act3_loop.jan"}},
};

inline constexpr EmoteCueRow kEmoteCueRows[] = {
    {"RA", {"GLRA042RA@commonvoice", "GLRA067RA@commonvoice", "MIAB007RA@mivoice", "BBAP008RA@bbvoice", "GLRA064RA@commonvoice", "CAIG001RA@cavoice", "FINI042RA@cavoice", "CAEM004RA@cabhvoice"}},
    {"LI", {"CALD002LI@cavoice", "CALK010LI@cavoice", "", "CALP008LI@cavoice", "ASLV017LI@asvoice", "ASAP004LI@aslbvoice", "ASAP004LI@aslbvoice", "ASCA073LI@asvoice"}},
    {"DO", {"CAAW003DO@cakcvoice", "BBBI123DO@bbvoice", "", "CAGL004DO@cakcvoice", "", "CAGL011DO@cakcvoice", "", "BBBI122DO@bbvoice"}},
    {"SA", {"SAIN001SA@savoice", "CASE007SA@casavoice", "SAIN017SA@savoice", "ASCA012SA@asvoice", "ASCA063SA@asvoice", "SASS001SA@savoice", "ASAP010SA@aslbvoice", "SAFH002SA@savoice"}},
    {"MI", {"MITU106MI@mivoice", "MINO011MI@mivoice", "CAMD016MI@cabhvoice", "MINO003MI@mivoice", "ASCA057MI@asvoice", "MINO040MI@mivoice", "MINO005MI@mivoice", "MINO025MI@mivoice"}},
    {"FO", {"GLAG020FO@commonvoice", "CAKR000FO@cajavoice", "", "CAKK007FO@cajavoice", "GLGO024FO@commonvoice", "CAHJ000FO@cavoice", "CAGA014FO@cabuvoice", "CAKO000FO@cajavoice"}},
    {"CO", {"BBBI084CO@bbvoice", "LOAJ027CO@lovoice", "", "BBAB015CO@bbvoice", "BBAD036CO@bbvoice", "CAMZ031CO@cakcvoice", "BBAC030CO@bbvoice", "BBBO097CO@bbvoice"}},
    {"BO", {"", "ASAY015BO@asvoice", "", "ASBR181BO@asgrvoice", "ASBR188BO@asgrvoice", "ASBR185BO@asgrvoice", "", "ASBR121BO@asgrvoice"}},
    {"BZ", {"CADN000BZ@cabhvoice", "BBBK200BZ@bbvoice", "", "BBLI009BZ@bbvoice", "CAHE000BZ@cabhvoice", "GLGO015BZ@commonvoice", "", "MIAC002BZ@mivoice"}},
    {"SH", {"", "ASLS023SH@asvoice", "ASLB002SH@aslbvoice", "ASUP012SH@asupvoice", "ASLB007SH@aslbvoice", "ASUP005SH@asupvoice", "", "ASSI001SH@aslbvoice"}},
    {"LO", {"ASAI000LO@aslbvoice", "ASAI009LO@aslbvoice", "", "ASAI002LO@aslbvoice", "ASLS035LO@asvoice", "ASAO001LO@aslbvoice", "", "ASLS024LO@asvoice"}},
    {"GM", {"MMAB068GM@mmvoice", "MMAL023GM@mmvoice", "", "MMAF009GM@mmvoice", "", "MMAL026GM@mmvoice", "MMAF010GM@mmvoice", "MMAB011GM@mmvoice"}},
    {"GL", {"ASGT006GL@asgrvoice", "GLGO026GL@commonvoice", "", "ASGT008GL@asgrvoice", "GLGO026GL@commonvoice", "ASGD013GL@asgrvoice", "", ""}},
    {"FR", {"ASAS001FR@ascovoice", "WWBT009FR@wwvoice", "", "WWBT007FR@wwvoice", "WWBF015FR@wwvoice", "ASFD011FR@ascovoice", "WWBT009FR@wwvoice", ""}},
    {"CH", {"CABG011CH@cagpvoice", "CABG013CH@cagpvoice", "MIAB014CH@mivoice", "CABG011CH@cagpvoice", "GLGO014CH@commonvoice", "CAMI015CH@cakcvoice", "", "CABG013CH@cagpvoice"}},
    {"BN", {"BBAG000BN@bbvoice", "CAHE018BN@cabhvoice", "", "CAAJ001BN@cagpvoice", "", "CAIC003BN@cagpvoice", "CACQ014BN@cakcvoice", "CAHE016BN@cabhvoice"}},
    {"MF", {"CAFE001MF@camavoice", "", "", "", "", "CAHA000MF@cagpvoice", "", ""}},
    {"MH", {"", "GLGO007MH@commonvoice", "", "CAGR001MH@cavoice", "GLGO007MH@commonvoice", "", "", "CAAT016MH@cagpvoice"}},
    {"PH", {"CACD089PH@calivoice", "CACH103PH@calivoice", "", "CAGN000PH@cavoice", "", "CACC088PH@calivoice", "CABS021PH@calivoice", "CABX045PH@calivoice"}},
    {"QU", {"CAGC019QU@cavoice", "CACI110QU@calivoice", "CABR014QU@calivoice", "CAGN001QU@cavoice", "CACH102QU@calivoice", "", "CABW037QU@calivoice", "CABU027QU@calivoice"}},
    {"VE", {"CABB005VE@calivoice", "CABA060VE@cakcvoice", "", "BBAA000VE@bbvoice", "GLGO000VE@commonvoice", "", "", "CABA063VE@cakcvoice"}},
    {"MA", {"BVAG007MA@bvvoice", "BVAG006MA@bvvoice", "", "BVAG008MA@bvvoice", "", "BVAG010MA@bvvoice", "", ""}},
    {"NP", {"ASFD002NP@ascovoice", "ASFI022NP@ascovoice", "", "ASFI012NP@ascovoice", "ASFI010NP@ascovoice", "WWBF003NP@wwvoice", "ASFI021NP@ascovoice", "WWBS000NP@wwvoice"}},
    {"OL", {"", "MCAS001OL@mcvoice", "", "", "MCAP000OL@mcvoice", "MCAB009OL@mcvoice", "MCAA002OL@mcvoice", "MCAP000OL@mcvoice"}},
    {"CB", {"BVCI000CB@bvvoice", "", "", "BVAE018CB@bvvoice", "BVAE000CB@bvvoice", "", "", ""}},
    {"BU", {"", "MCAJ005BU@mcvoice", "", "MCAM011BU@mcvoice", "MCAE008BU@mcvoice", "MCAJ001BU@mcvoice", "", ""}},
    {"CF", {"MIAC003CF@mivoice", "CABK200CF@camavoice", "MIAB001CF@mivoice", "CADH002CF@camavoice", "", "", "", "CAMG050CF@camavoice"}},
    {"EL", {"CAAF043EL@cavoice", "", "", "BBBM040EL@bbvoice", "", "CAQZ007EL@cavoice", "CAAX043EL@cakcvoice", "CAAE041EL@cagpvoice"}},
    {"NI", {"", "CAQQ010NI@cakcvoice", "", "CAQS024NI@cakcvoice", "", "CAQZ025NI@cavoice", "", "CAQZ030NI@cavoice"}},
    {"JT", {"CAHQ000JT@camavoice", "BBBM029JT@bbvoice", "CAHQ002JT@camavoice", "", "CAHP005JT@camavoice", "BBBM020JT@bbvoice", "", "CAHQ003JT@camavoice"}},
    {"KI", {"", "CAQZ023KI@cavoice", "", "CAQZ023KI@cavoice", "", "", "", ""}},
    {"FA", {"CAQZ024FA@cavoice", "", "", "CAAV003FA@cakcvoice", "", "CAIN000FA@cakcvoice", "", ""}},
    {"CM", {"MIAC004CM@mivoice", "CABL063CM@camavoice", "MIAB008CM@mivoice", "", "BBBO086CM@bbvoice", "MIQZ010CM@mivoice", "", "CAMF006CM@camavoice"}},
    {"TI", {"", "", "", "BVTR004TI@bvvoice", "", "", "", ""}},
    {"DR", {"", "", "", "BVDI001DR@bvvoice", "", "", "", ""}},
    {"EA", {"BVEI000EA@bvvoice", "BVEI001EA@bvvoice", "", "", "", "", "", ""}},
    {"ED", {"", "ASBV002ED@ascovoice", "", "BVWW008ED@bvvoice", "ASBV006ED@ascovoice", "BVAK006ED@bvvoice", "", "ASET030ED@asvoice"}},
    {"CR", {"ASCD023CR@ascovoice", "ASCD028CR@ascovoice", "", "ASCD021CR@ascovoice", "ASII005CR@ascovoice", "", "", "ASCR002CR@ascovoice"}},
    {"BE", {"THBS000BE@thvoice", "", "", "", "THAB003BE@thvoice", "THAD010BE@thvoice", "THSD077BE@thvoice", "THBS002BE@thvoice"}},
    {"JA", {"", "", "", "THBR008JA@thvoice", "THBR000JA@thvoice", "THBR019JA@thvoice", "", ""}},
    {"PT", {"THBN005PT@thvoice", "", "", "THBN002PT@thvoice", "THBN007PT@thvoice", "THBN009PT@thvoice", "", "THBN011PT@thvoice"}},
    {"DM", {"MMAP020DM@mmvoice", "", "", "MMAP039DM@mmvoice", "MMAP012DM@mmvoice", "", "", "MMAP033DM@mmvoice"}},
    {"RS", {"", "", "", "MMAQ000RS@mmvoice", "MMAM005RS@mmvoice", "MMAG003RS@mmvoice", "", ""}},
    {"EV", {"MCAL013EV@mcvoice", "", "", "MCAM004EV@mcvoice", "MCAM012EV@mcvoice", "MCFU014EV@mcvoice", "MCAL005EV@mcvoice", "MCAL012EV@mcvoice"}},
    {"BD", {"", "", "", "", "", "BVWT023BD@bvvoice", "", ""}},
    {"KN", {"", "", "", "", "", "WWBD002KN@wwvoice", "WWBZ009KN@wwvoice", "WWBZ009KN@wwvoice"}},
    {"MP", {"", "CAAR015MP@cabhvoice", "", "CAGC004MP@cavoice", "", "CAGX001MP@calivoice", "", ""}},
    {"CP", {"MIAB002CP@mivoice", "", "MIAB002CP@mivoice", "BBBM017CP@bbvoice", "GLGO013CP@commonvoice", "", "", "CAPQ004CP@cagpvoice"}},
    {"CL", {"BVCO004CL@bvvoice", "BVCO060CL@bvvoice", "", "BVCO018CL@bvvoice", "", "BVCO022CL@bvvoice", "BVCO076CL@bvvoice", "BVCO067CL@bvvoice"}},
    {"SB", {"BVST061SB@bvvoice", "BVST007SB@bvvoice", "", "BVST016SB@bvvoice", "", "BVST064SB@bvvoice", "BVST003SB@bvvoice", "BVST018SB@bvvoice"}},
    {"DA", {"BVDA006DA@bvvoice", "BVDA048DA@bvvoice", "", "BVDA060DA@bvvoice", "BVDA015DA@bvvoice", "BVDA066DA@bvvoice", "BVDA006DA@bvvoice", "BVDA048DA@bvvoice"}},
    {"LA", {"", "BVCH003LA@bvvoice", "BVCH020LA@bvvoice", "BVCH024LA@bvvoice", "BVCH005LA@bvvoice", "BVVI012LA@bvvoice", "BVCH006LA@bvvoice", "BVCH009LA@bvvoice"}},
    {"PL", {"ASAA001PL@asvoice", "ASAA013PL@asvoice", "", "ASAA014PL@asvoice", "", "ASAA000PL@asvoice", "ASSH013PL@asvoice", "ASAA013PL@asvoice"}},
    {"DN", {"MIDD004DN@mivoice", "MIDD001DN@mivoice", "MIDD005DN@mivoice", "MIDD010DN@mivoice", "MIDD002DN@mivoice", "MIDD027DN@mivoice", "MIDD005DN@mivoice", "MIDD003DN@mivoice"}},
    {"LC", {"", "LOCP005LC@lovoice", "", "LOCP036LC@lovoice", "", "LOCP006LC@lovoice", "", "LOCP029LC@lovoice"}},
    {"LP", {"LOIN001LP@lovoice", "LOIN005LP@lovoice", "", "", "", "LOIN007LP@lovoice", "", "LOIN005LP@lovoice"}},
    {"LY", {"LOIN002LY@lovoice", "", "", "", "", "LOIN006LY@lovoice", "", ""}},
    {"HT", {"", "THAK010HT@thvoice", "", "THAL007HT@thvoice", "THAJ007HT@thvoice", "THAU003HT@thvoice", "", "THAL007HT@thvoice"}},
    {"HF", {"THAZ002HF@thvoice", "THSD034HF@thvoice", "THSD104HF@thvoice", "", "THSD039HF@thvoice", "THAX001HF@thvoice", "", "THSD067HF@thvoice"}},
    {"SN", {"", "WWBC003SN@wwvoice", "", "WWAO001SN@wwvoice", "", "WWAP000SN@wwvoice", "WWAQ000SN@wwvoice", "WWBC003SN@wwvoice"}},
    {"CN", {"", "WWAX002CN@wwvoice", "", "WWAF001CN@wwvoice", "WWAR010CN@wwvoice", "WWAR004CN@wwvoice", "WWAK002CN@wwvoice", "WWAX002CN@wwvoice"}},
    {"MM", {"", "WWAS004MM@wwvoice", "", "", "", "", "WWAS001MM@wwvoice", ""}},
    {"SD", {"", "WWAW002SD@wwvoice", "", "WWBS005SD@wwvoice", "WWAV002SD@wwvoice", "WWBA004SD@wwvoice", "WWAW002SD@wwvoice", ""}},
};

// Ticks an emote stays on screen. Most gestures fit in about two seconds. Raz's wave starts with
// a long bow, and his victory dance is a full routine, so both need longer to play out.
inline constexpr int emote_anim_ticks(std::string_view anim) {
    if (anim == "anims/dartnew/idle_bowandwave.jan") return 170;
    if (anim == "anims/dartnew/victorydance.jan") return 178;
    return 66;
}

} // namespace psycoop
