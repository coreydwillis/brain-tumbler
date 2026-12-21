using System.Collections.Generic;
using System;
using System.Drawing;

namespace PsyCoopDX
{
    sealed class CharacterEntry
    {
        public readonly string Id;
        public readonly string DisplayName;
        public readonly string Role;
        public readonly Color AccentColor;
        public string Name { get { return DisplayName + " - " + Role; } }

        public CharacterEntry(string id, string displayName, string role, string accentHex)
        {
            Id = id;
            DisplayName = displayName;
            Role = role;
            AccentColor = ColorTranslator.FromHtml(accentHex);
        }
        public override string ToString() { return Name; }
    }

    sealed class WorldEntry
    {
        public readonly string Code;
        public readonly string Name;
        public WorldEntry(string code, string name) { Code = code; Name = name; }
        public override string ToString() { return Name; }
    }

    sealed class WorldCategory
    {
        public readonly string Name;
        public readonly WorldEntry[] Levels;
        public WorldCategory(string name, WorldEntry[] levels) { Name = name; Levels = levels; }
        public override string ToString() { return Name; }
    }

    sealed class ModeEntry
    {
        public readonly string Id;
        public readonly string Name;
        public readonly string Summary;
        public ModeEntry(string id, string name, string summary) { Id = id; Name = name; Summary = summary; }
        public override string ToString() { return Name; }
    }

    static class PsyCoopData
    {
        public static readonly CharacterEntry[] Characters =
        {
            new CharacterEntry("raz", "Razputin Aquato", "Psychic Cadet", "#5ee06a"),
            new CharacterEntry("lili", "Lili Zanotto", "Psychic Camper", "#e85698"),
            new CharacterEntry("dogen", "Dogen Boole", "Tin-Foil Telepath", "#5ca4f6"),
            new CharacterEntry("sasha", "Sasha Nein", "Psychonauts Agent", "#8fa3b8"),
            new CharacterEntry("milla", "Milla Vodello", "Levitation Master", "#3ad4a2"),
            new CharacterEntry("ford", "Ford Cruller", "Camp Leader", "#d99a4e"),
            new CharacterEntry("oleander", "Coach Oleander", "Basic Braining Coach", "#7ea85a"),
            new CharacterEntry("boyd", "Boyd Cooper", "The Milkman", "#b57ee0"),
            new CharacterEntry("straitjacket", "Straitjacket Raz", "Asylum Disguise", "#c8cee0"),
            new CharacterEntry("bobby", "Bobby Zilch", "Camp Bully", "#f27c38"),
            new CharacterEntry("censor", "Censor", "Mental Security", "#e64855"),
            new CharacterEntry("sheegor", "Sheegor (Turtle Lady)", "Turtle Lady", "#b07ae8"),
            new CharacterEntry("loboto", "Dr. Loboto", "Mad Dentist", "#6be39a"),
            new CharacterEntry("gman", "G-Man", "Road Crew Agent", "#7b93ad"),
            new CharacterEntry("gloria", "Gloria Von Gouton", "Theater Star", "#f2b85c"),
            new CharacterEntry("fred", "Fred Bonaparte", "Asylum Orderly", "#5e8ff2"),
            new CharacterEntry("chloe", "Chloe Barge", "Space Believer", "#73e6b8"),
            new CharacterEntry("benny", "Benny Fideleo", "Bobby's Sidekick", "#eb9e57"),
            new CharacterEntry("maloof", "Maloof Canola", "Whispering Rock Camper", "#d984c7"),
            new CharacterEntry("mikhail", "Mikhail Bulgakov", "Bear Fighter", "#e05c52"),
            new CharacterEntry("phoebe", "Phoebe Love", "Camp Drummer", "#f570ad"),
            new CharacterEntry("quentin", "Quentin Hedgemouse", "Camp DJ", "#57d6f5"),
            new CharacterEntry("vernon", "Vernon Tripe", "Camp Storyteller", "#b8d170"),
            new CharacterEntry("matador", "El Odio (Matador)", "Velvetopia Boss", "#f53d57"),
            new CharacterEntry("napoleon", "Napoleon Bonaparte", "Waterloo General", "#527af5"),
            new CharacterEntry("bvraz", "Velvetopia Raz", "Neon Blacklight Raz", "#fa47e0"),
            new CharacterEntry("ninjaford", "Ninja Ford", "Secret Ninja Disguise", "#38dbba"),
            new CharacterEntry("chefford", "Chef Ford", "Lodge Chef", "#f5efdb"),
            new CharacterEntry("kidcoach", "Young Oleander", "Meat Circus Kid", "#eb7547"),
            new CharacterEntry("cobra", "El Cobra (Luchador)", "Velvetopia Wrestler", "#3de06b"),
            new CharacterEntry("butcher", "The Butcher", "Meat Circus Boss", "#db3d3d"),
            new CharacterEntry("fredtshirt", "Casual Fred", "Off-Duty Orderly", "#b8d6f5"),
            new CharacterEntry("crystal", "Crystal Flowers", "Camp Cheerleader", "#fa8fd1"),
            new CharacterEntry("elton", "Elton Fir", "Lake Explorer", "#70db9e"),
            new CharacterEntry("nils", "Nils Lutefisk", "Whispering Rock Camper", "#8fb8f5"),
            new CharacterEntry("jt", "J.T. Hoofburger", "Camp Guitarist", "#ebad57"),
            new CharacterEntry("kitty", "Kitty Bubai", "Camp Cheerleader", "#f56bb8"),
            new CharacterEntry("franke", "Franke Athens", "Camp Cheerleader", "#b87af5"),
            new CharacterEntry("clem", "Clem Foote", "Camp Cheerleader", "#5ce0c7"),
            new CharacterEntry("scoutford", "Scoutmaster Ford", "Camp Ranger", "#9ed670"),
            new CharacterEntry("skipperford", "Admiral Ford", "Boathouse Captain", "#47a3f5"),
            new CharacterEntry("tiger", "El Tiger (Luchador)", "Velvetopia Wrestler", "#fa9e2e"),
            new CharacterEntry("dragon", "El Dragon (Luchador)", "Velvetopia Wrestler", "#f54747"),
            new CharacterEntry("eagle", "El Eagle (Luchador)", "Velvetopia Wrestler", "#f5db47"),
            new CharacterEntry("edgar", "Edgar Teglee", "Velvetopia Artist", "#e0579e"),
            new CharacterEntry("crispin", "Crispin Whytehead", "Asylum Orderly", "#d1e6f5"),
            new CharacterEntry("becky", "Becky (Stagehand)", "Gloria's Theater", "#b38feb"),
            new CharacterEntry("jasper", "Jasper Rolls (Critic)", "Theater Critic", "#e6a35c"),
            new CharacterEntry("phantom", "The Phantom", "Masked Saboteur", "#9e47c7"),
            new CharacterEntry("denmother", "Den Mother", "Milkman Boss", "#db578f"),
            new CharacterEntry("squirt", "Rainbow Squirt", "Milkman Scout", "#57db85"),
            new CharacterEntry("kochamara", "Kochamara (Ultra Coach)", "Lungfishopolis Boss", "#fa5238"),
            new CharacterEntry("knifethrower", "Knife Thrower", "Meat Circus Troupe", "#f0705c"),
            new CharacterEntry("augustus", "Augustus Aquato", "Circus Acrobat", "#e03d6b"),
            new CharacterEntry("demonbunny", "Meat Circus Bunny", "Flaming Menace", "#fa6b8f"),
            new CharacterEntry("burlycensor", "Burly Censor", "Heavy Enforcer", "#eb3342"),
            new CharacterEntry("bulldog", "Bulldog Painter", "Velvetopia Painter", "#eb8a57"),
            new CharacterEntry("knight", "Hearty Knight", "Waterloo Champion", "#c7d1e6"),
            new CharacterEntry("milka", "Milka Phage", "Camp Secret Agent", "#a36be0"),
            new CharacterEntry("chops", "James Chops", "Whispering Rock Camper", "#f09e66"),
            new CharacterEntry("elka", "Elka Doom", "Whispering Rock Camper", "#b58ce0"),
            new CharacterEntry("bear", "Camp Bear", "Whispering Rock Wildlife", "#ac8059"),
            new CharacterEntry("cougar", "Camp Cougar", "Whispering Rock Wildlife", "#cfad77"),
            new CharacterEntry("elodio", "El Odio", "Black Velvetopia Boss", "#be4e56"),
            new CharacterEntry("linda", "Linda", "Lake Oblongata", "#8f9f63"),
            new CharacterEntry("megacensor", "Mega Censor", "Mind Enemy", "#bc7959"),
            new CharacterEntry("squirrel", "Camp Squirrel", "Whispering Rock Wildlife", "#e29a61"),
            new CharacterEntry("salamander", "Camp Salamander", "Whispering Rock Wildlife", "#7fb384"),
            new CharacterEntry("collie", "Collie Painter", "Velvetopia Painter", "#c9563f"),
            new CharacterEntry("dalmatian", "Dalmatian Painter", "Velvetopia Painter", "#d8d64a"),
            new CharacterEntry("stbernard", "St. Bernard Painter", "Velvetopia Painter", "#d99b3c"),
            new CharacterEntry("lampita", "Lampita Pasionado", "Flamenco Dancer", "#d8343b"),
            new CharacterEntry("bigcensor", "Big Censor", "Mind Enemy", "#8c4a52"),
            new CharacterEntry("bombcensor", "Bomb Censor", "Mind Enemy", "#f08a3c"),
            new CharacterEntry("pokeylope", "Mr. Pokeylope", "Asylum Turtle", "#8fae62"),
            new CharacterEntry("milkman", "The Milkman", "Conspiracy Legend", "#e8ecf4"),
            new CharacterEntry("pigtaildancer", "Pigtail Dancer", "Party Dancer", "#8f86d6"),
            new CharacterEntry("afrodancer", "Afro Dancer", "Party Dancer", "#d22f8c"),
            new CharacterEntry("conedancer", "Cone Hat Dancer", "Party Dancer", "#e2603a"),
            new CharacterEntry("tophatdancer", "Top Hat Dancer", "Party Dancer", "#6a4fd0"),
            new CharacterEntry("zealot", "Lungfish Zealot", "Resistance Fighter", "#4f86c9"),
            new CharacterEntry("lungfishofficer", "Lungfish Officer", "Lungfishopolis Police", "#2f7f86"),
            new CharacterEntry("lungfishlady", "Lungfish Lady", "Lungfishopolis Citizen", "#c9793f"),
            new CharacterEntry("lungfishgent", "Lungfish Gentleman", "Lungfishopolis Citizen", "#7d4a96"),
            new CharacterEntry("hellhound", "Hellhound", "Theater Enemy", "#4456b8"),
            new CharacterEntry("thistle", "Thistle", "Theater Actor", "#a9c93c"),
            new CharacterEntry("flower", "Happy Flower", "Theater Actor", "#46c7dd"),
            new CharacterEntry("puppy", "Happy Puppy", "Theater Actor", "#cf9b4a"),
            new CharacterEntry("harpy", "Harpy", "Theater Enemy", "#8a3fc2"),
            new CharacterEntry("birdie", "Happy Bird", "Theater Actor", "#62b6e0"),
            new CharacterEntry("snails", "Bucket of Snails", "Waterloo Piece", "#b7a173"),
            new CharacterEntry("carpenter", "Waterloo Carpenter", "Waterloo Piece", "#cfae6b"),
            new CharacterEntry("militia", "Peasant Militia", "Waterloo Piece", "#a8642f"),
            new CharacterEntry("soldier", "Waterloo Soldier", "Waterloo Piece", "#4c79c4"),
            new CharacterEntry("cannon", "Walking Cannon", "Waterloo Enemy", "#6c5a86"),
            new CharacterEntry("nightmare", "Nightmare", "Mind Enemy", "#6a3aa8"),
            new CharacterEntry("rat", "Asylum Rat", "Asylum Pest", "#9a6f62"),
            new CharacterEntry("rabbit", "Circus Rabbit", "Meat Circus Pet", "#f2b8bd"),
            new CharacterEntry("seagull", "Seagull", "Lake Oblongata Wildlife", "#c9d3dc"),
            new CharacterEntry("crow", "Asylum Crow", "Asylum Wildlife", "#5a5f8c"),
        };

        public static readonly WorldCategory[] WorldCategories =
        {
            new WorldCategory("Campgrounds (Day)", new[]
            {
                new WorldEntry("CAMA", "Main Grounds (CAMA)"),
                new WorldEntry("CAGP", "GPC & Wilderness (CAGP)"),
                new WorldEntry("CAKC", "Kids' Cabins (CAKC)"),
                new WorldEntry("CABH", "Boathouse & Beach (CABH)"),
                new WorldEntry("CARE", "Reception Area (CARE)"),
                new WorldEntry("CALI", "Main Lodge (CALI)"),
                new WorldEntry("CABU", "Bunkhouse (CABU)"),
                new WorldEntry("CAJA", "Ford's Sanctuary (CAJA)"),
                new WorldEntry("CASA", "Sasha's Lab (CASA)"),
                new WorldEntry("LLLL", "Lair of the Lungfish (LLLL)"),
            }),
            new WorldCategory("Campgrounds (Night)", new[]
            {
                new WorldEntry("CAMA_NIGHT", "Main Grounds - Night (CAMA_NIGHT)"),
                new WorldEntry("CAGP_NIGHT", "GPC & Wilderness - Night (CAGP_NIGHT)"),
                new WorldEntry("CAKC_NIGHT", "Kids' Cabins - Night (CAKC_NIGHT)"),
                new WorldEntry("CABH_NIGHT", "Boathouse & Beach - Night (CABH_NIGHT)"),
                new WorldEntry("CARE_NIGHT", "Reception Area - Night (CARE_NIGHT)"),
                new WorldEntry("CALI_NIGHT", "Main Lodge - Night (CALI_NIGHT)"),
            }),
            new WorldCategory("Thorney Towers Asylum", new[]
            {
                new WorldEntry("ASGR", "Asylum Grounds (ASGR)"),
                new WorldEntry("ASCO", "Asylum Lower Floors (ASCO)"),
                new WorldEntry("ASUP", "Asylum Upper Floors (ASUP)"),
                new WorldEntry("ASLB", "Dr. Loboto's Lab (ASLB)"),
                new WorldEntry("ASRU", "Asylum Ruins (ASRU)"),
            }),
            new WorldCategory("Mental Worlds I", new[]
            {
                new WorldEntry("BBA1", "Basic Braining: Course 1 (BBA1)"),
                new WorldEntry("BBA2", "Basic Braining: Course 2 (BBA2)"),
                new WorldEntry("BBLT", "Basic Braining: Finale (BBLT)"),
                new WorldEntry("SACU", "Sasha's Shooting Gallery (SACU)"),
                new WorldEntry("NIMP", "Brain Tumbler: Woods (NIMP)"),
                new WorldEntry("NIBA", "Brain Tumbler: Brain Tank (NIBA)"),
                new WorldEntry("MIFL", "Milla's Dance Party: Lounge (MIFL)"),
                new WorldEntry("MIMM", "Milla's Dance Party: Race (MIMM)"),
                new WorldEntry("MILL", "Milla's Dance Party: Party (MILL)"),
                new WorldEntry("LOMA", "Lungfishopolis (LOMA)"),
                new WorldEntry("LOCB", "Lungfishopolis: Kochamara (LOCB)"),
                new WorldEntry("MMI1", "Milkman: Neighborhood (MMI1)"),
            }),
            new WorldCategory("Mental Worlds II", new[]
            {
                new WorldEntry("MMI2", "Milkman: Book Depository (MMI2)"),
                new WorldEntry("MMDM", "Milkman: Den Mother (MMDM)"),
                new WorldEntry("THMS", "Gloria's Theater: Stage (THMS)"),
                new WorldEntry("THCW", "Gloria's Theater: Catwalks (THCW)"),
                new WorldEntry("THFB", "Gloria's Theater: Boss (THFB)"),
                new WorldEntry("WWMA", "Waterloo World (WWMA)"),
                new WorldEntry("MCTC", "Meat Circus: Tent City (MCTC)"),
                new WorldEntry("MCBB", "Meat Circus: The Big Top (MCBB)"),
            }),
            new WorldCategory("Black Velvetopia", new[]
            {
                new WorldEntry("BVES", "Edgar's Sanctuary (BVES)"),
                new WorldEntry("BVRB", "Bull Run (BVRB)"),
                new WorldEntry("BVMA", "Matador Arena (BVMA)"),
                new WorldEntry("BVWT", "Wrestler: El Tiger (BVWT)"),
                new WorldEntry("BVWE", "Wrestler: El Eagle (BVWE)"),
                new WorldEntry("BVWD", "Wrestler: El Dragon (BVWD)"),
                new WorldEntry("BVWC", "Wrestler: El Cobra (BVWC)"),
            }),
        };

        public static Tuple<int, int> FindWorldCategoryAndIndex(string code)
        {
            var target = (code ?? "CAMA").Trim().ToUpperInvariant();
            for (int ci = 0; ci < WorldCategories.Length; ci++)
            {
                var lvls = WorldCategories[ci].Levels;
                for (int li = 0; li < lvls.Length; li++)
                {
                    if (string.Equals(lvls[li].Code, target, StringComparison.OrdinalIgnoreCase))
                        return Tuple.Create(ci, li);
                }
            }
            return Tuple.Create(0, 0);
        }

        public static readonly WorldEntry[] Worlds =
        {
            new WorldEntry("CAMA", "Campgrounds: Main Grounds (CAMA)"),
            new WorldEntry("CAGP", "Campgrounds: GPC & Wilderness (CAGP)"),
            new WorldEntry("CAKC", "Campgrounds: Kids' Cabins (CAKC)"),
            new WorldEntry("CABH", "Campgrounds: Boathouse & Beach (CABH)"),
            new WorldEntry("CARE", "Campgrounds: Reception Area (CARE)"),
            new WorldEntry("CALI", "Campgrounds: Main Lodge (CALI)"),
            new WorldEntry("CABU", "Campgrounds: Bunkhouse (CABU)"),
            new WorldEntry("CAJA", "Campgrounds: Ford's Sanctuary (CAJA)"),
            new WorldEntry("CASA", "Campgrounds: Sasha's Underground Lab (CASA)"),
            new WorldEntry("LLLL", "Lake: Lair of the Lungfish (LLLL)"),
            new WorldEntry("CAMA_NIGHT", "Campgrounds (Night): Main Grounds (CAMA_NIGHT)"),
            new WorldEntry("CAGP_NIGHT", "Campgrounds (Night): GPC & Wilderness (CAGP_NIGHT)"),
            new WorldEntry("CAKC_NIGHT", "Campgrounds (Night): Kids' Cabins (CAKC_NIGHT)"),
            new WorldEntry("CABH_NIGHT", "Campgrounds (Night): Boathouse & Beach (CABH_NIGHT)"),
            new WorldEntry("CARE_NIGHT", "Campgrounds (Night): Reception Area (CARE_NIGHT)"),
            new WorldEntry("CALI_NIGHT", "Campgrounds (Night): Main Lodge (CALI_NIGHT)"),
            new WorldEntry("ASGR", "Asylum: Grounds (ASGR)"),
            new WorldEntry("ASCO", "Asylum: Lower Floors (ASCO)"),
            new WorldEntry("ASUP", "Asylum: Upper Floors (ASUP)"),
            new WorldEntry("ASLB", "Asylum: Dr. Loboto's Lab (ASLB)"),
            new WorldEntry("ASRU", "Asylum: Ruins (ASRU)"),
            new WorldEntry("BBA1", "Basic Braining: Course 1 (BBA1)"),
            new WorldEntry("BBA2", "Basic Braining: Course 2 (BBA2)"),
            new WorldEntry("BBLT", "Basic Braining: Finale (BBLT)"),
            new WorldEntry("SACU", "Sasha's Shooting Gallery (SACU)"),
            new WorldEntry("NIMP", "Brain Tumbler: The Woods (NIMP)"),
            new WorldEntry("NIBA", "Brain Tumbler: Brain Tank (NIBA)"),
            new WorldEntry("MIFL", "Milla's Dance Party: Lounge (MIFL)"),
            new WorldEntry("MIMM", "Milla's Dance Party: Race (MIMM)"),
            new WorldEntry("MILL", "Milla's Dance Party: Party (MILL)"),
            new WorldEntry("LOMA", "Lungfishopolis (LOMA)"),
            new WorldEntry("LOCB", "Lungfishopolis: Kochamara (LOCB)"),
            new WorldEntry("MMI1", "The Milkman Conspiracy: Neighborhood (MMI1)"),
            new WorldEntry("MMI2", "The Milkman Conspiracy: Book Depository (MMI2)"),
            new WorldEntry("MMDM", "The Milkman Conspiracy: Den Mother (MMDM)"),
            new WorldEntry("THMS", "Gloria's Theater: Stage (THMS)"),
            new WorldEntry("THCW", "Gloria's Theater: Catwalks (THCW)"),
            new WorldEntry("THFB", "Gloria's Theater: Boss (THFB)"),
            new WorldEntry("WWMA", "Waterloo World (WWMA)"),
            new WorldEntry("BVES", "Black Velvetopia: Sanctuary (BVES)"),
            new WorldEntry("BVRB", "Black Velvetopia: Bull Run (BVRB)"),
            new WorldEntry("BVMA", "Black Velvetopia: Matador Arena (BVMA)"),
            new WorldEntry("BVWT", "Black Velvetopia: El Tiger (BVWT)"),
            new WorldEntry("BVWE", "Black Velvetopia: El Eagle (BVWE)"),
            new WorldEntry("BVWD", "Black Velvetopia: El Dragon (BVWD)"),
            new WorldEntry("BVWC", "Black Velvetopia: El Cobra (BVWC)"),
            new WorldEntry("MCTC", "Meat Circus: Tent City (MCTC)"),
            new WorldEntry("MCBB", "Meat Circus: The Big Top (MCBB)"),
        };

        public static bool UsesSharedRoundLength(string mode)
        {
            switch (mode)
            {
                case "hide_and_seek": case "tag": case "figment_hunt": case "king_of_the_mind":
                case "mental_race": case "infection": case "keep_away": case "floor_is_lava":
                case "freeze_tag": case "bounty_hunt": case "battle_royale": return true;
                default: return false;
            }
        }

        public static bool UsesSharedScoreGoal(string mode)
        {
            return mode == "figment_hunt" || mode == "king_of_the_mind" || mode == "keep_away" ||
                   mode == "bounty_hunt";
        }

        // The game clamps these modes' round length and score goal to its own limits.
        static int[] RoundLimits(string mode)
        {
            if (mode == "bounty_hunt") return new[] { 45, 360 };
            if (mode == "battle_royale") return new[] { 60, 360 };
            return new[] { 30, 600 };
        }

        static int[] ScoreLimits(string mode)
        {
            if (mode == "figment_hunt") return new[] { 50, 1000 };
            if (mode == "bounty_hunt") return new[] { 100, 1000 };
            return new[] { 50, 500 };
        }

        public static string ModeRulesPreview(string mode, int round, int score, int hiding, int shield)
        {
            var details = new List<string>();
            if (mode == "hide_and_seek") details.Add(Math.Min(120, Math.Max(5, hiding)) + "s to hide");
            if (mode == "tag") details.Add(Math.Min(10, Math.Max(1, shield)) + "s tag-back shield");
            if (UsesSharedRoundLength(mode))
            {
                var r = RoundLimits(mode);
                int seconds = Math.Min(r[1], Math.Max(r[0], round));
                details.Add(seconds + (mode == "battle_royale" ? "s after the sky-drop" : "s round"));
            }
            if (UsesSharedScoreGoal(mode))
            {
                var g = ScoreLimits(mode);
                details.Add(Math.Min(g[1], Math.Max(g[0], score)) + " pts to win");
            }
            if (mode == "hot_potato") details.Add("Starts with a 15s fuse");
            return string.Join(" · ", details);
        }

        public static readonly ModeEntry[] Modes =
        {
            new ModeEntry("coop", "Co-op Campaign (Shared World & Progression)", "CO-OP: Shared PSI powers, collectibles, breakables, F4 Psychic Rally (+2 health), and team Discovery Feed."),
            new ModeEntry("freeroam", "Free-Roam Hangout (Open Sandbox)", "FREE-ROAM: Chill sandbox with all 8 PSI powers, key items & 48 maps unlocked! Drop portals (/townportal), emote (B), or /photo."),
            new ModeEntry("hide_and_seek", "Hide & Seek (Seeker Freeze, Tags & Scores)", "HIDE & SEEK: Seeker freeze countdown, hidden radar opponents, +100/tag, +250 hider survival win."),
            new ModeEntry("tag", "Psychic Tag (Chase & Survival Points)", "PSYCHIC TAG: Timed chase with a tag-back shield, +10 pts/2s survival, +25 pts to transfer IT."),
            new ModeEntry("figment_hunt", "Figment Hunt (Collectible Point Race)", "FIGMENT HUNT: Race to the score goal (Figments +10, First Find +15, Cards/Vaults/Baggage +25)."),
            new ModeEntry("king_of_the_mind", "King of the Mind (Hold Rotating Psychic Beacon)", "KING OF THE MIND: Hold rotating golden 3D beacon (+10/s solo, +5/s contested)."),
            new ModeEntry("mental_race", "Mental Race (5-Checkpoint Circuit Race)", "MENTAL RACE: Follow personal cyan 3D & radar beacons through 5 checkpoints (+25 each, +100 finish)."),
            new ModeEntry("infection", "Censor Infection (Survive the Growing Censor Swarm)", "CENSOR INFECTION: Censors hunt and convert Survivors. Survivors earn +15 pts every 3s and +250 pts for outlasting the round."),
            new ModeEntry("boss_rush", "Boss Rush (7-Boss Co-op Speedrun Gauntlet)", "BOSS RUSH: Defeat all 7 Psychonauts bosses back-to-back with speedrun timer, All PSI Powers & Revive!"),
            new ModeEntry("keep_away", "Psychic Crown (Golden Relic Keep-Away)", "PSYCHIC CROWN: Hold the golden relic (+10 pts/s) and evade rivals; tag holder after 2.5s shield to steal (+25 pts)!"),
            new ModeEntry("floor_is_lava", "Floor Is Lava (Rising Psychic Lava Survival)", "FLOOR IS LAVA: Climb to high ground before each rising lava wave erupts! +30 pts/wave, +150 pts last standing!"),
            new ModeEntry("freeze_tag", "Psychic Freeze Tag (Team Stasis & Thaw)", "FREEZE TAG: Taggers freeze Runners (+25); unfrozen teammates touch frozen allies to thaw (+25 pts & 2.5s shield)!"),
            new ModeEntry("hot_potato", "Psychic Hot Potato (Ticking Bomb Survival)", "HOT POTATO: Pass the shrinking-fuse Psychic Bomb (+20 pts) before detonation eliminates the holder! Last standing wins (+150 pts)!"),
            new ModeEntry("bounty_hunt", "Psychic Bounty Hunt (Most Wanted PvP)", "BOUNTY HUNT: Hunt the pulsing red Most Wanted target for escalating 50-150 PT bounties! PvP auto-enables; first to target score wins!"),
            new ModeEntry("battle_royale", "Psychic Battle Royale (Sky-Drop Survival)", "BATTLE ROYALE: Float slowly from the sky into the map (WASD to steer), stay inside the shrinking Safe Zone, and be Last Mind Standing (+150 pts)!"),
        };
    }
}
