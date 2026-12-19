using System;

namespace PsyCoopDX
{
    sealed class CharacterEntry
    {
        public readonly string Id;
        public readonly string Name;
        public CharacterEntry(string id, string name) { Id = id; Name = name; }
        public override string ToString() { return Name; }
    }

    sealed class WorldEntry
    {
        public readonly string Code;
        public readonly string Name;
        public WorldEntry(string code, string name) { Code = code; Name = name; }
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
            new CharacterEntry("raz", "Razputin Aquato - Psychic Acrobat"),
            new CharacterEntry("lili", "Lili Zanotto - Campground Rebel"),
            new CharacterEntry("dogen", "Dogen Boole - Telekinetic Tin-Foil Kid"),
            new CharacterEntry("sasha", "Sasha Nein - PSI-Blast Agent"),
            new CharacterEntry("milla", "Milla Vodello - Levitation Agent"),
            new CharacterEntry("ford", "Ford Cruller - Campground Grand Head"),
            new CharacterEntry("oleander", "Coach Oleander - Basic Braining Coach"),
            new CharacterEntry("boyd", "Boyd Cooper - Milkman Security Guard"),
            new CharacterEntry("straitjacket", "Straitjacket Raz - Asylum Disguise"),
            new CharacterEntry("bobby", "Bobby Zilch - Campground Bully"),
            new CharacterEntry("censor", "Censor - Mental Stamp Enforcer"),
            new CharacterEntry("sheegor", "Sheegor - Turtle Lady"),
            new CharacterEntry("loboto", "Dr. Loboto - Mad Brain Dentist"),
            new CharacterEntry("gman", "G-Man - Undercover Road Crew Agent"),
            new CharacterEntry("gloria", "Gloria Von Gouton - Theater Diva"),
            new CharacterEntry("fred", "Fred Bonaparte - Asylum Orderly"),
            new CharacterEntry("chloe", "Chloe Barge - Cosmic Stargazer"),
            new CharacterEntry("benny", "Benny Fideleo - Bobby's Sidekick"),
            new CharacterEntry("maloof", "Maloof Canola - Timid Camper"),
            new CharacterEntry("mikhail", "Mikhail Bulgakov - Bear Wrestler"),
            new CharacterEntry("phoebe", "Phoebe Love - Pyrokinetic Drummer"),
            new CharacterEntry("quentin", "Quentin Hedgemouse - Groovy Bassist"),
            new CharacterEntry("vernon", "Vernon Tripe - Storyteller Camper"),
            new CharacterEntry("matador", "El Odio - Velvetopia Matador"),
            new CharacterEntry("napoleon", "Napoleon Bonaparte - Waterloo Strategist"),
            new CharacterEntry("bvraz", "Velvetopia Raz - Blacklight Raz"),
            new CharacterEntry("ninjaford", "Ninja Ford - Stealth Master"),
            new CharacterEntry("chefford", "Chef Ford - Lodge Kitchen Cook"),
            new CharacterEntry("kidcoach", "Young Oleander - Boyhood Coach"),
            new CharacterEntry("cobra", "El Cobra - Velvetopia Luchador"),
            new CharacterEntry("butcher", "The Butcher - Meat Circus Boss"),
            new CharacterEntry("fredtshirt", "Casual Fred - Off-Duty Orderly"),
            new CharacterEntry("crystal", "Crystal Flowers - Cheerleader Camper"),
            new CharacterEntry("elton", "Elton Fir - Canoe Enthusiast"),
            new CharacterEntry("nils", "Nils Lutefisk - Romantic Camper"),
            new CharacterEntry("jt", "J.T. Hoofburger - Banjo Cowboy"),
            new CharacterEntry("kitty", "Kitty Bubai - Cheerleader Camper"),
            new CharacterEntry("franke", "Franke Athens - Cheerleader Camper"),
            new CharacterEntry("clem", "Clem Foote - Camp Cheer Captain"),
            new CharacterEntry("scoutford", "Scoutmaster Ford - Camp Badge Guide"),
            new CharacterEntry("skipperford", "Admiral Ford - Lake Boathouse Captain"),
            new CharacterEntry("tiger", "El Tiger - Velvetopia Luchador"),
            new CharacterEntry("dragon", "El Dragon - Velvetopia Luchador"),
            new CharacterEntry("eagle", "El Eagle - Velvetopia Luchador"),
            new CharacterEntry("edgar", "Edgar Teglee - Velvetopia Artist"),
            new CharacterEntry("crispin", "Crispin Whytehead - Asylum Gatekeeper"),
            new CharacterEntry("becky", "Becky - Theater Stagehand"),
            new CharacterEntry("jasper", "Jasper Rolls - Theater Critic"),
            new CharacterEntry("phantom", "The Phantom - Theater Saboteur"),
            new CharacterEntry("denmother", "Den Mother - Rainbow Scout Leader"),
            new CharacterEntry("squirt", "Rainbow Squirt - Girl Scout Agent"),
            new CharacterEntry("kochamara", "Kochamara - Ultra Coach Hero"),
            new CharacterEntry("knifethrower", "Knife Thrower - Meat Circus Performer"),
            new CharacterEntry("augustus", "Augustus Aquato - Circus Ringmaster"),
            new CharacterEntry("demonbunny", "Meat Circus Bunny - Haunted Plush"),
            new CharacterEntry("burlycensor", "Burly Censor - Heavy Mental Brawler"),
            new CharacterEntry("bulldog", "Bulldog Painter - Velvetopia Artist"),
            new CharacterEntry("knight", "Hearty Knight - Waterloo Vanguard"),
            new CharacterEntry("milka", "Milka Phage - Invisible Camper"),
            new CharacterEntry("chops", "James Chops - Camp DJ"),
        };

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

        public static readonly ModeEntry[] Modes =
        {
            new ModeEntry("coop", "Co-op Campaign (Shared World & Progression)", "CO-OP: Shared PSI powers, collectibles, breakables, F4 Psychic Rally (+2 health), and team Discovery Feed."),
            new ModeEntry("freeroam", "Free-Roam Hangout (Open Sandbox)", "FREE-ROAM: Chill sandbox with all 8 PSI powers, key items & 48 maps unlocked! Drop portals (/townportal), emote (B), or /photo."),
            new ModeEntry("hide_and_seek", "Hide & Seek (Seeker Freeze, Tags & Scores)", "HIDE & SEEK: 20s Seeker freeze countdown, hidden radar opponents, +100/tag, +250 hider survival win."),
            new ModeEntry("tag", "Psychic Tag (Timed Hot-Potato & Survival Points)", "PSYCHIC TAG: 120s chase with 3s shield, +10 pts/2s survival, +25 pts to transfer IT."),
            new ModeEntry("figment_hunt", "Figment Hunt (Collectible Race to 200 Pts)", "FIGMENT HUNT: First to 200 pts wins (Figments +10, First Find +15, Cards/Vaults/Baggage +25)."),
            new ModeEntry("king_of_the_mind", "King of the Mind (Hold Rotating Psychic Beacon)", "KING OF THE MIND: Hold rotating golden 3D beacon (+10/s solo, +5/s contested). First to 150 pts wins."),
            new ModeEntry("mental_race", "Mental Race (5-Checkpoint Circuit Race)", "MENTAL RACE: Follow personal cyan 3D & radar beacons through 5 checkpoints (+25 each, +100 finish)."),
            new ModeEntry("infection", "Censor Infection (Survive the Growing Censor Swarm)", "CENSOR INFECTION: Alpha Censor morphs & hunts Survivors (+15/3s). Survive 90s (+250) or infect all."),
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
