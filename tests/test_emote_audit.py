"""The review sheet must cover the same roster and choices as the game."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import audit_emotes as audit


class EmoteAuditTests(unittest.TestCase):
    def test_help_follow_and_praise_voice_matches(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        for key, expected in {
            ("sasha", "Help"): "SAAK018SA@savoice",
            ("ford", "Help"): "CAFV000FO@cavoice",
            ("ford", "GG"): "CAKX001FO@cavoice",
            ("gman", "Help"): "MMAD002GM@mmvoice",
            ("edgar", "Help"): "BVED002ED@bvvoice",
            ("becky", "Help"): "THSD045BE@thvoice",
            ("augustus", "Follow"): "MCFU021EV@mcvoice",
            ("lampita", "Help"): "BVOT001LA@bvvoice",
            ("maloof", "Wave"): "CAHA003MF@cavoice",
            ("kidcoach", "Wave"): "MCAD003OL@mcvoice",
            ("denmother", "Wave"): "MMAP000DM@mmvoice",
        }.items():
            self.assertEqual(cues[key], expected, key)
        for name in ("pigtaildancer", "afrodancer", "conedancer", "tophatdancer"):
            self.assertEqual(cues[name, "Wave"], "MIDD008DN@mivoice")
            self.assertEqual(cues[name, "Dance"], "MIDD005DN@mivoice")
            self.assertEqual(cues[name, "Help"], "MIDD020DN@mivoice")

    def test_native_lengths_check_headers(self):
        class Package:
            files = {"good": True, "bad": True, "invalid": True}

            def read(self, path):
                if path == "invalid":
                    return b"XAJP"
                return b"XAJP" + struct.pack("<I", 201) + b"\0\0" + struct.pack("<H", 90) + b"\0" * 6

        tables = ('// Native .jan lengths\n'
                  'if (anim == "good") return 90;\n'
                  'if (anim == "bad") return 80;\n'
                  'if (anim == "invalid") return 90;\n'
                  'if (anim == "missing") return 90;')
        self.assertEqual(audit.native_lengths(tables, Package()),
                         [("bad", "frame count differs"), ("invalid", "unsupported header"),
                          ("missing", "missing from package")])
    def test_all_characters_and_dogen_choices(self):
        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        self.assertEqual(len(rows), 800)
        self.assertEqual(len({(name, emote) for name, emote, *_ in rows}), 800)
        self.assertTrue(all(animation and cue for _, _, animation, cue, _ in rows))
        dogen = {emote: (animation, cue) for name, emote, animation, cue, _ in rows if name == "dogen"}
        self.assertEqual(dogen["Wave"], ("anims/dogen/psycoop_wave.jan", "CAAW003DO@cavoice"))
        self.assertEqual(dogen["Follow"], ("anims/dogen/psycoop_follow.jan", "CAAW008DO@cavoice"))
        self.assertEqual(dogen["Dance"][1], "GLGO003DO@commonvoice")
        dalmatian = {emote: cue for name, emote, _, cue, _ in rows if name == "dalmatian"}
        self.assertEqual(dalmatian["Wave"], "BVDA052DA@bvvoice")
        self.assertEqual(dalmatian["Follow"], "BVDA006DA@bvvoice")

    def test_laugh_cues_use_recorded_laughter(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        cues = {name: cue for name, emote, _, cue, _ in rows if emote == "Laugh"}
        self.assertEqual(cues["loboto"], "ASAI009LO@asvoice")
        self.assertEqual(cues["butcher"], "MCAJ005BU@mcvoice")

    def test_laugh_and_help_retargets_for_adults(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, folder, idle, help_ in (("sasha", "sasha", "sasha/sasha_idle1", False),
                                        ("gloria", "gloria", "gloria/gloriatalka", True),
                                        ("fred", "fred_bonaparte", "fred_bonaparte/bona_idle", True),
                                        ("fredtshirt", "fred_bonaparte", "fred_bonaparte/bona_idle", True),
                                        ("napoleon", "napoleon", "napoleon/nap_stand_game_idle", False)):
            for emote, motion, donor in [("Laugh", "laugh", "laugh01")] + ([("Help", "cower", "cower01")] if help_ else []):
                output = f"anims/{folder}/psycoop_{motion}.jan"
                self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_laugh_and_help_retargets_for_staff(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, folder, idle in (
            ("ford", "janitor", "janitor/idle1_janitor"),
            ("ninjaford", "janitor", "janitor/idle1_janitor"),
            ("chefford", "janitor", "janitor/idle1_janitor"),
            ("scoutford", "janitor", "janitor/idle1_janitor"),
            ("skipperford", "janitor", "janitor/idle1_janitor"),
            ("oleander", "coach", "coach/coach_breathe"),
            ("boyd", "boyd", "boyd/idle1"),
            ("loboto", "lobato", "lobato/lobatoposea_breathe"),
            ("edgar", "edgar_teglee", "edgar_teglee/edgar_generictalk_standinga"),
        ):
            for emote, motion, donor in (("Laugh", "laugh", "laugh01"), ("Help", "cower", "cower01")):
                output = f"anims/{folder}/psycoop_{motion}.jan"
                self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_laugh_and_help_retargets_for_more_characters(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, folder, idle, laugh in (
            ("sheegor", "shegore", "shegore/posea_breathe", True),
            ("bulldog", "streetpainters", "streetpainters/breath", True),
            ("collie", "streetpainters", "streetpainters/breath", True),
            ("dalmatian", "streetpainters", "streetpainters/breath", True),
            ("stbernard", "streetpainters", "streetpainters/breath", True),
            ("becky", "becky", "becky/breath_pose01", True),
            ("kochamara", "ultracoach", "ultracoach/ultracoachbreathe", True),
            ("denmother", "denmother", "denmother/dm_combatidle", False),
            ("butcher", "butcher", "butcher/butcher_breathe", False),
        ):
            for emote, motion, donor in [("Help", "cower", "cower01")] + ([("Laugh", "laugh", "laugh01")] if laugh else []):
                output = f"anims/{folder}/psycoop_{motion}.jan"
                self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_laugh_and_help_retargets(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, idle, help_ in (("bobby", "bobby/b_breathe", False),
                                  ("jasper", "jasper/breathidle", True),
                                  ("phantom", "phantom/phantom_breathe", True),
                                  ("knifethrower", "knifethrower/breathe_idle", True)):
            for emote, motion, donor in [("Laugh", "laugh", "laugh01")] + ([("Help", "cower", "cower01")] if help_ else []):
                output = f"anims/{name}/psycoop_{motion}.jan"
                self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)
        self.assertEqual(animations["bobby", "Help"], "anims/bobby/cower.jan")

    def test_laugh_and_help_for_orderly_matador_and_officers(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, folder, idle in (
            ("crispin", "orderly", "orderly/ord_pose"),
            ("matador", "matador", "matador/matador_a_breathe"),
            ("kidcoach", "kid_coach", "kid_coach/kidcoach_idle"),
            ("napoleon", "napoleon", "napoleon/nap_stand_game_idle"),
        ):
            for emote, motion, donor in (("Laugh", "laugh", "laugh01"), ("Help", "cower", "cower01")):
                output = f"anims/{folder}/psycoop_{motion}.jan"
                self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_laugh_and_help_for_milla_sasha_and_gman(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, idle, motions in (
            ("milla", "milla/meditate", ("laugh", "cower")),
            ("sasha", "sasha/sasha_idle1", ("cower",)),
            ("gman", "gman/arrestsequence_idle", ("laugh", "cower")),
        ):
            for motion in motions:
                emote, donor = ("Laugh", "laugh01") if motion == "laugh" else ("Help", "cower01")
                output = f"anims/{name}/psycoop_{motion}.jan"
                self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_help_for_creatures(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        for name, motion in (("cougar", "cougar/confusion"), ("squirrel", "squirrel/confusion"),
                             ("thistle", "thistles/confusionreaction"), ("harpy", "harpies/harpiesscreamprep")):
            self.assertEqual(animations[name, "Help"], f"anims/{motion}.jan")

    def test_help_for_lungfish_citizens(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        self.assertEqual(animations["zealot", "Help"], "anims/lungfish_citizens/lfcmini_freedom.jan")
        for name in ("lungfishofficer", "lungfishgent"):
            self.assertEqual(animations[name, "Help"], "anims/lungfish_citizens/backaway1.jan")

    def test_laugh_and_help_for_luchadors_and_censors(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for names, folder, idle in (
            (("cobra", "tiger", "dragon", "eagle"), "luchalibre", "luchalibre/cobraidle1"),
            (("censor", "burlycensor", "bombcensor"), "censor1l", "censor1l/idle1"),
            (("bigcensor",), "censor2l", "censor2l/idle"),
        ):
            for emote, motion, donor in (("Laugh", "laugh", "laugh01"), ("Help", "cower", "cower01")):
                output = f"anims/{folder}/psycoop_{motion}.jan"
                for name in names:
                    self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_gg_for_milla_dancers(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        for name in ("pigtaildancer", "afrodancer", "conedancer", "tophatdancer"):
            self.assertEqual(animations[name, "GG"], "anims/milladancers/dancer_cheering_extended.jan")

    def test_laugh_and_help_for_dancers_and_squirt(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {(name, emote): anim for name, emote, anim, _, _ in rows}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for names, folder, idle in (
            (("pigtaildancer", "afrodancer", "conedancer", "tophatdancer"), "milladancers", "milladancers/dancer_idle"),
            (("squirt",), "rainbow_squirts", "rainbow_squirts/idle1"),
        ):
            for emote, motion, donor in (("Laugh", "laugh", "laugh01"), ("Help", "cower", "cower01")):
                output = f"anims/{folder}/psycoop_{motion}.jan"
                for name in names:
                    self.assertEqual(animations[name, emote], output)
                self.assertIn(f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                              f'"anims/campkids/{donor}.jan", "{output}"}}', cache)

    def test_dance_retargets_for_unique_rigs(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        dances = {name: animation for name, emote, animation, _, _ in rows if emote == "Dance"}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        for name, idle in (("jasper", "jasper/breathidle"),
                           ("phantom", "phantom/phantom_breathe"),
                           ("knifethrower", "knifethrower/breathe_idle")):
            output = f"anims/{name}/psycoop_dance.jan"
            self.assertEqual(dances[name], output, name)
            job = (f'{{"anims/{idle}.jan", "anims/campkids/breathe.jan", '
                   f'"anims/campkids/dance01.jan", "{output}"}}')
            self.assertIn(job, cache, name)

    def test_humanoid_dances_use_retargeted_animations(self):
        import re

        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        dances = {name: animation for name, emote, animation, _, _ in rows if emote == "Dance"}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        jobs = dict((output, idle) for idle, output in re.findall(
            r'\{"([^"]+)",\s*"anims/campkids/breathe.jan",\s*'
            r'"anims/campkids/dance01.jan",\s*"([^"]+)"\}', cache))
        for name, folder, idle in (
            ("bobby", "bobby", "bobby/b_breathe"),
            ("gloria", "gloria", "gloria/gloriatalka"),
            ("fred", "fred_bonaparte", "fred_bonaparte/bona_idle"),
            ("fredtshirt", "fred_bonaparte", "fred_bonaparte/bona_idle"),
            ("napoleon", "napoleon", "napoleon/nap_stand_game_idle"),
        ):
            output = f"anims/{folder}/psycoop_dance.jan"
            self.assertEqual(dances[name], output, name)
            self.assertEqual(jobs[output], f"anims/{idle}.jan", name)

    def test_follow_retargets_match_character_skeletons(self):
        import re

        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        animations = {name: animation for name, emote, animation, _, _ in rows if emote == "Follow"}
        cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
        jobs = re.findall(r'\{"([^"]+)",\s*"anims/campkids/breathe.jan",\s*'
                          r'"anims/campkids/elka_comehere.jan",\s*"([^"]+)"\}', cache)
        outputs = {output for _, output in jobs}
        for name in ("lili", "benny", "sasha", "ford", "boyd", "edgar", "crispin", "kidcoach", "becky"):
            animation = animations[name]
            self.assertTrue(animation.endswith("follow.jan"), name)
            self.assertIn(animation, outputs, name)
        selected = {animation for animation in animations.values() if animation.endswith("follow.jan")}
        self.assertEqual(len(outputs), 41)
        self.assertEqual(outputs, selected)

    def test_follow_uses_distinct_character_skeletons(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {name: animation for name, emote, animation, _, _ in rows if emote == "Follow"}
        for name, folder in {
            "milla": "milla", "bobby": "bobby", "gloria": "gloria",
            "fred": "fred_bonaparte", "fredtshirt": "fred_bonaparte",
            "napoleon": "napoleon", "jasper": "jasper", "phantom": "phantom",
            "knifethrower": "knifethrower", "augustus": "razdad", "milkman": "boyd/boydmilkcrate",
        }.items():
            self.assertEqual(animations[name], f"anims/{folder}/psycoop_follow.jan", name)

    def test_follow_shared_lucha_and_dancer_rigs(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {name: animation for name, emote, animation, _, _ in rows if emote == "Follow"}
        for names, folder in ((("cobra", "tiger", "dragon", "eagle"), "luchalibre"),
                              (("pigtaildancer", "afrodancer", "conedancer", "tophatdancer"), "milladancers")):
            for name in names:
                self.assertEqual(animations[name], f"anims/{folder}/psycoop_follow.jan", name)

    def test_follow_censor_and_theater_rigs(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {name: animation for name, emote, animation, _, _ in rows if emote == "Follow"}
        for name, folder in {"censor": "censor1l", "burlycensor": "censor1l",
                             "bombcensor": "censor1l", "megacensor": "megacensor",
                             "thistle": "thistles", "flower": "flowers"}.items():
            self.assertEqual(animations[name], f"anims/{folder}/psycoop_follow.jan", name)

    def test_follow_lungfish_citizen_rigs(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        animations = {name: animation for name, emote, animation, _, _ in rows if emote == "Follow"}
        for name, rig in {"zealot": "mini", "lungfishofficer": "male",
                          "lungfishgent": "male", "lungfishlady": "woman"}.items():
            self.assertEqual(animations[name], f"anims/lungfish_citizens/psycoop_{rig}_follow.jan", name)

    def test_character_greeting_and_dance_cues(self):
        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        for key, expected in {
            ("fred", "Wave"): "ASWV001FR@asvoice",
            ("fredtshirt", "Wave"): "ASWV001FR@asvoice",
            ("maloof", "Wave"): "CAHA003MF@cavoice",
            ("vernon", "Wave"): "CACO001VE@cavoice",
            ("chloe", "Dance"): "MIAB006CH@mivoice",
        }.items():
            self.assertEqual(cues[key], expected)

    def test_character_emotes_use_matching_lines(self):
        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        self.assertEqual(cues["milla", "Help"], "MINO042MI@mivoice")
        self.assertEqual(cues["milla", "Dance"], "MITU098MI@mivoice")
        self.assertEqual(cues["milla", "Follow"], "MITU204MI@mivoice")
        self.assertEqual(cues["raz", "Follow"], "BBBI119RA@bbvoice")
        self.assertEqual(cues["ford", "Laugh"], "ASBQ002FO@asvoice")
        self.assertEqual(cues["kidcoach", "Laugh"], "MCVI002OL@mcvoice")

    def test_boyd_and_pokeylope_use_their_own_voice(self):
        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        self.assertEqual(cues["boyd", "Wave"], "ASBR122BO@asvoice")
        self.assertEqual(cues["boyd", "Follow"], "ASBR121BO@asvoice")
        self.assertEqual(cues["boyd", "GG"], "ASBR197BO@asvoice")
        self.assertEqual(cues["pokeylope", "Taunt"], "ASBH004PL@asvoice")
        self.assertEqual(cues["pokeylope", "Wave"], "ASAA001PL@asvoice")
        self.assertEqual(cues["elton", "Follow"], "CAQT001EF@cavoice")

    def test_follow_uses_sound_when_character_has_no_fitting_line(self):
        mods = ROOT / "src/mods"
        rows = list(audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                     (mods / "emote_tables.h").read_text(encoding="utf-8")))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        self.assertEqual(cues["soldier", "Follow"], "LungfishWhistle")
        self.assertEqual(cues["militia", "Follow"], "LungfishWhistle")
        self.assertEqual(cues["collie", "Follow"], "LungfishWhistle")
        self.assertEqual(cues["stbernard", "Help"], "AlertDefault")
        self.assertEqual(cues["collie", "Help"], "AlertDefault")
        self.assertEqual(cues["bulldog", "Help"], "AlertDefault")

    def test_further_character_voice_matches(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        for key, expected in {
            ("jasper", "Cheer"): "THBU002JA@thvoice",
            ("jasper", "GG"): "THBU003JA@thvoice",
            ("knight", "Cheer"): "WWAT003KN@wwvoice",
            ("knight", "Laugh"): "WWBD000KN@wwvoice",
            ("knight", "Follow"): "WWAQ004KN@wwvoice",
            ("gman", "Laugh"): "MMAL010GM@mmvoice",
            ("edgar", "Wave"): "ASAW001ED@asvoice",
        }.items():
            self.assertEqual(cues[key], expected)

    def test_next_character_voice_matches(self):
        mods = ROOT / "src/mods"
        rows = audit.selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                                (mods / "emote_tables.h").read_text(encoding="utf-8"))
        cues = {(name, emote): cue for name, emote, _, cue, _ in rows}
        for key, expected in {
            ("ford", "Wave"): "CAIY000FO@cavoice",
            ("bobby", "Taunt"): "CAHE008BZ@cavoice",
            ("benny", "Taunt"): "CAHE018BN@cavoice",
            ("quentin", "Follow"): "CABZ066QU@cavoice",
            ("elton", "Cheer"): "CAJR008EF@cavoice",
            ("nils", "Taunt"): "CAQN002NI@cavoice",
            ("crispin", "Wave"): "ASCD001CR@asvoice",
            ("squirt", "Wave"): "MMAG000RS@mmvoice",
            ("flower", "Dance"): "THSD068HF@thvoice",
        }.items():
            self.assertEqual(cues[key], expected)

    def test_localized_lines_rejects_truncated_records(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "test.lub").write_bytes(b"CAAW003DO\0" + struct.pack("<I", 4) + b"Hi!\0" +
                                               b"GLGO003DO\0" + struct.pack("<I", 10) + b"GLGO004MP\0" +
                                               b"CAAW004DO\0" + struct.pack("<I", 999))
            self.assertEqual(audit.localized_lines(folder), {"CAAW003DO": "Hi!"})


if __name__ == "__main__":
    unittest.main()
