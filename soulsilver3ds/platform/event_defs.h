/* The seasonal events, one entry each. This table is the whole event: dates, gifts, every line the game says, the hunt, the rewards and the
 * names on the tree page. A new event is a new entry here plus its art (docs/EVENTS.md); no game hook and no pspoke patch changes.
 * Included by xmas.c only. Ids are the game's own numbers (species, items, moves); tools/event_check.sh prints their names and checks the
 * gifts with PKHeX. Text: two lines of at most 40 characters, only letters, digits, space and . , ! ? ' - : / (tools/xmas_test.c checks it).
 * NEVER reorder entries, reuse a key, or change the hunt ids of an event that has run: the progress file on the SD card depends on them. */
enum { NAT_ADAMANT = 3, NAT_TIMID = 10, NAT_JOLLY = 13, NAT_MODEST = 15 };
/* ids of tools/xmas_ids_golden.txt as mask bytes: 5, 6, 16-26, 30 */
#define EV_HUNT_VALENTINE { 0x60, 0x00, 0xFF, 0x47 }
/* 0-3, 5-10, 16-19, 21, 23, 30, 31: Routes 29-32 and 34-39, New Bark, Cherrygrove, Violet, Azalea, Goldenrod, Ecruteak, National Park, Ruins of Alph */
#define EV_HUNT_EASTER { 0xEF, 0x07, 0xAF, 0xC0 }
/* 2-4, 7-9, 12, 18, 19, 21, 23, 24, 31: Routes 31-33, 36-38 and 43, Violet, Azalea, Goldenrod, Ecruteak, Mahogany, Ruins of Alph */
#define EV_HUNT_HALLOWEEN { 0x9C, 0x13, 0xAC, 0x81 }
static const EvDef kEv[EV_COUNT] = {
  { /* EV_XMAS: Christmas in Johto 2026. key "xmas" and a fixed year keep the progress files of the first release (xmas_<hash>.bin) */
    .key = "xmas", .title = "CHRISTMAS", .year = 2026, .m0 = 12, .d0 = 24, .m1 = 1, .d1 = 1,
    .stays = 1, /* the hunt, the tree and the outfits stay after the last day. 0 = the whole event ends on its last day */
    .gift = {
      { 225, 36, NAT_JOLLY, 0, 0, 1 /* Master Ball */, { 252, 8, 420 }, { 252, 8, 420, 332 } },      /* Delibird: Fake Out, Ice Punch, Ice Shard, Aerial Ace */
      { 234, 36, NAT_ADAMANT, 0, 0, 231 /* Lucky Egg */, { 224, 0, 0 }, { 224, 216, 89, 389 } },     /* Stantler: Megahorn, Return, Earthquake, Sucker Punch */
      { 133, 36, NAT_TIMID, 1, 1, 229 /* Everstone */, { 273, 281, 0 }, { 273, 281, 226, 216 } } },  /* shiny Eevee: Wish, Yawn, Baton Pass, Return */
    .bonusItem = 497, /* Friend Ball */
    .giftOutfit = XMAS_OUT_SANTA,
    .text = {
      [EVT_GREET] = "Happy holidays, Trainer!\nI have three gifts for Johto's trainers.",
      [EVT_BYE] = "Come back any time before the\nholidays are over!",
      [EVT_DONE] = "A little holiday magic for you!\nI added a Friend Ball. Save to keep it.",
      [EVT_PROGRESS] = "Happy holidays again!\nOrnaments found: ",
      [EVT_FOUND] = "You found a Christmas ornament!\n",
      [EVT_PICK] = "Collector's Gift", "Trainer's Gift", "Companion's Gift",
      [EVT_REVEAL] = "The Collector's Gift!\nDelibird, holding a Master Ball.", "The Trainer's Gift!\nStantler, holding a Lucky Egg.", "The Companion's Gift!\nA shiny Eevee, holding an Everstone.",
      [EVT_REVEALB] = "Level 36, Jolly nature,\nability Vital Spirit.", "Level 36, Adamant nature,\nability Intimidate.", "Level 36, Timid nature,\nability Adaptability.",
      [EVT_MOVES] = "It knows Fake Out, Ice Punch,\nIce Shard and Aerial Ace.", "It knows Megahorn, Return,\nEarthquake and Sucker Punch.", "It knows Wish, Yawn,\nBaton Pass and Return." },
    .huntAll = 1,
    .reward = { { 53, 1, 0, "PP Max", "A quarter of the ornaments!\nYou got a PP Max." }, { 0, 0, XMAS_OUT_ELF, "Elf outfit", 0 },
                { 50, 5, 0, "5 Rare Candy", "Three quarters of them!\nYou got 5 Rare Candy." }, { 0, 0, XMAS_OUT_SNOWMAN, "Snowman outfit", 0 } },
    .things = "ORNAMENTS", .complete = "Your tree is", .outfit = { "Santa", "Elf", "Snowman" } },
  { /* EV_VALENTINE: Valentine's in Johto, every year. Fourteen hidden hearts, in the ten Johto towns and cities plus Routes 34 and 35,
     * the National Park and the Lake of Rage */
    .key = "val", .title = "VALENTINE'S", .year = 0, .firstYear = 2027, .m0 = 2, .d0 = 8, .m1 = 2, .d1 = 16, .stays = 0,
    .gift = {
      { 370, 36, NAT_TIMID, 0, 0, 280 /* Destiny Knot */, { 453, 392, 0 }, { 453, 392, 58, 186 } },   /* Luvdisc: Aqua Jet, Aqua Ring, Ice Beam, Sweet Kiss */
      { 175, 36, NAT_MODEST, 1, 0, 107 /* Shiny Stone */, { 417, 0, 0 }, { 417, 273, 53, 247 } },       /* Togepi: Nasty Plot, Wish, Flamethrower, Shadow Ball */
      { 280, 36, NAT_MODEST, 1, 1, 218 /* Soothe Bell */, { 194, 261, 0 }, { 194, 261, 94, 85 } } },  /* shiny Ralts: Destiny Bond, Will-O-Wisp, Psychic, Thunderbolt */
    .bonusItem = 496, /* Love Ball */
    .giftOutfit = 1, /* Sweetheart */
    .text = {
      [EVT_GREET] = "Happy Valentine's Day, Trainer!\nI have three gifts to share.",
      [EVT_BYE] = "Come back any time before\nValentine's week is over!",
      [EVT_DONE] = "Take good care of each other!\nI added a Love Ball. Save to keep it.",
      [EVT_PROGRESS] = "Happy Valentine's Day!\nHearts found: ",
      [EVT_FOUND] = "You found a Valentine heart!\n",
      [EVT_PICK] = "Sweetheart Gift", "Charming Gift", "True Heart Gift",
      [EVT_REVEAL] = "The Sweetheart Gift!\nLuvdisc, holding a Destiny Knot.", "The Charming Gift!\nTogepi, holding a Shiny Stone.", "The True Heart Gift!\nA shiny Ralts, holding a Soothe Bell.",
      [EVT_REVEALB] = "Level 36, Timid nature,\nability Swift Swim.", "Level 36, Modest nature,\nability Serene Grace.", "Level 36, Modest nature,\nability Trace.",
      [EVT_MOVES] = "It knows Aqua Jet, Aqua Ring,\nIce Beam and Sweet Kiss.", "It knows Nasty Plot, Wish,\nFlamethrower and Shadow Ball.", "It knows Destiny Bond, Will-O-Wisp,\nPsychic and Thunderbolt." },
    .huntAll = 0, .hunt = EV_HUNT_VALENTINE,
    .reward = { { 93, 5, 0, "Heart Scales", "A quarter of the hearts!\nYou got 5 Heart Scales." }, { 0, 0, 2, "Royal outfit", 0 },
                { 53, 1, 0, "PP Max", "Three quarters of them!\nYou got a PP Max." }, { 0, 0, 3, "Cupid outfit", 0 } },
    .things = "HEARTS", .complete = "Your wreath is", .outfit = { "Sweetheart", "Royal", "Cupid" } },
  { /* EV_EASTER: from the Sunday before Easter to Easter Monday, every year. Eighteen eggs in the west of Johto, none behind the Elite Four */
    .key = "easter", .title = "EASTER", .year = 0, .firstYear = 2027, .easter = 1, .d0 = 7, .d1 = 1, .stays = 0,
    .gift = {
      { 427, 36, NAT_JOLLY, 0, 0, 251 /* Silk Scarf */, { 252, 227, 0 }, { 252, 227, 216, 86 } },     /* Buneary: Fake Out, Encore, Return, Thunder Wave */
      { 102, 36, NAT_MODEST, 0, 0, 239 /* Miracle Seed */, { 246, 0, 0 }, { 246, 79, 94, 412 } },     /* Exeggcute: AncientPower, Sleep Powder, Psychic, Energy Ball */
      { 255, 36, NAT_JOLLY, 0, 1, 249 /* Charcoal */, { 226, 0, 0 }, { 226, 14, 332, 157 } } },       /* shiny Torchic: Baton Pass, Swords Dance, Aerial Ace, Rock Slide */
    .bonusItem = 492, /* Fast Ball */
    .giftOutfit = 1, /* Bonnet */
    .text = {
      [EVT_GREET] = "Happy Easter, Trainer!\nI have three gifts in my basket.",
      [EVT_BYE] = "Come back any time before\nEaster week is over!",
      [EVT_DONE] = "Enjoy the spring together!\nI added a Fast Ball. Save to keep it.",
      [EVT_PROGRESS] = "Happy Easter!\nEggs found: ",
      [EVT_FOUND] = "You found an Easter egg!\n",
      [EVT_PICK] = "Bunny Gift", "Basket Gift", "Golden Chick Gift",
      [EVT_REVEAL] = "The Bunny Gift!\nBuneary, holding a Silk Scarf.", "The Basket Gift!\nExeggcute, holding a Miracle Seed.", "The Golden Chick Gift!\nA shiny Torchic, holding Charcoal.",
      [EVT_REVEALB] = "Level 36, Jolly nature,\nability Run Away.", "Level 36, Modest nature,\nability Chlorophyll.", "Level 36, Jolly nature,\nability Blaze.",
      [EVT_MOVES] = "It knows Fake Out, Encore,\nReturn and Thunder Wave.", "It knows AncientPower, Sleep Powder,\nPsychic and Energy Ball.", "It knows Baton Pass, Swords Dance,\nAerial Ace and Rock Slide." },
    .huntAll = 0, .hunt = EV_HUNT_EASTER,
    .reward = { { 50, 3, 0, "3 Rare Candy", "A quarter of the eggs!\nYou got 3 Rare Candy." }, { 0, 0, 2, "Garden outfit", 0 },
                { 231, 1, 0, "Lucky Egg", "Three quarters of them!\nYou got a Lucky Egg." }, { 0, 0, 3, "Flower outfit", 0 } },
    .things = "EGGS", .complete = "Your basket is", .outfit = { "Bonnet", "Garden", "Flower" } },
  { /* EV_HALLOWEEN: every year. Thirteen jack-o'-lanterns in Johto's darker corners, none behind the Elite Four */
    .key = "hallow", .title = "HALLOWEEN", .year = 0, .firstYear = 2027, .m0 = 10, .d0 = 24, .m1 = 11, .d1 = 1, .stays = 0,
    .gift = {
      { 442, 36, NAT_MODEST, 0, 1, 111 /* Odd Keystone */, { 194, 220, 0 }, { 194, 220, 399, 347 } },  /* shiny Spiritomb: Destiny Bond, Pain Split, Dark Pulse, Calm Mind */
      { 94, 36, NAT_TIMID, 0, 1, 247 /* Spell Tag */, { 195, 261, 0 }, { 195, 261, 247, 85 } },        /* shiny Gengar: Perish Song, Will-O-Wisp, Shadow Ball, Thunderbolt */
      { 478, 36, NAT_TIMID, 0, 1, 213 /* BrightPowder */, { 191, 0, 0 }, { 191, 58, 247, 86 } } },     /* shiny Froslass: Spikes, Ice Beam, Shadow Ball, Thunder Wave */
    .bonusItem = 498, /* Moon Ball */
    .giftOutfit = 1, /* Black cat */
    .text = {
      [EVT_GREET] = "Happy Halloween, Trainer!\nTrick or treat? I have three treats.",
      [EVT_BYE] = "Come back any time before the\nlanterns burn out!",
      [EVT_DONE] = "Don't let it scare you!\nI added a Moon Ball. Save to keep it.",
      [EVT_PROGRESS] = "Happy Halloween!\nLanterns found: ",
      [EVT_FOUND] = "You found a jack-o'-lantern!\n",
      [EVT_PICK] = "Keystone Gift", "Shadow Gift", "Frozen Gift",
      [EVT_REVEAL] = "The Keystone Gift! A shiny\nSpiritomb, holding an Odd Keystone.", "The Shadow Gift!\nA shiny Gengar, holding a Spell Tag.", "The Frozen Gift! A shiny\nFroslass, holding BrightPowder.",
      [EVT_REVEALB] = "Level 36, Modest nature,\nability Pressure.", "Level 36, Timid nature,\nability Levitate.", "Level 36, Timid nature,\nability Snow Cloak.",
      [EVT_MOVES] = "It knows Destiny Bond, Pain Split,\nDark Pulse and Calm Mind.", "It knows Perish Song, Will-O-Wisp,\nShadow Ball and Thunderbolt.", "It knows Spikes, Ice Beam,\nShadow Ball and Thunder Wave." },
    .huntAll = 0, .hunt = EV_HUNT_HALLOWEEN,
    .reward = { { 50, 5, 0, "5 Rare Candy", "A quarter of the lanterns!\nYou got 5 Rare Candy." }, { 0, 0, 2, "Devil outfit", 0 },
                { 53, 1, 0, "PP Max", "Three quarters of them!\nYou got a PP Max." }, { 0, 0, 3, "Vampire outfit", 0 } },
    .things = "LANTERNS", .complete = "The old tree is", .outfit = { "Black cat", "Devil", "Vampire" } },
  { /* EV_NOEL: Christmas every year from 2027 on, with new gifts. Same art, places and outfits as the first one, its own progress */
    .key = "noel", .title = "CHRISTMAS", .year = 0, .firstYear = 2027, .m0 = 12, .d0 = 24, .m1 = 1, .d1 = 1, .stays = 0,
    .gift = {
      { 220, 36, NAT_ADAMANT, 1, 0, 246 /* NeverMeltIce */, { 246, 0, 0 }, { 246, 89, 420, 157 } },   /* Swinub: AncientPower, Earthquake, Ice Shard, Rock Slide */
      { 238, 36, NAT_TIMID, 0, 0, 268 /* Expert Belt */, { 252, 273, 0 }, { 252, 273, 58, 94 } },     /* Smoochum: Fake Out, Wish, Ice Beam, Psychic */
      { 361, 36, NAT_TIMID, 0, 1, 275 /* Focus Sash */, { 191, 0, 0 }, { 191, 58, 247, 182 } } },     /* shiny Snorunt: Spikes, Ice Beam, Shadow Ball, Protect */
    .bonusItem = 497, /* Friend Ball */
    .giftOutfit = XMAS_OUT_SANTA,
    .text = {
      [EVT_GREET] = "Happy holidays, Trainer!\nI have three new gifts this year.",
      [EVT_BYE] = "Come back any time before the\nholidays are over!",
      [EVT_DONE] = "A little holiday magic for you!\nI added a Friend Ball. Save to keep it.",
      [EVT_PROGRESS] = "Happy holidays again!\nOrnaments found: ",
      [EVT_FOUND] = "You found a Christmas ornament!\n",
      [EVT_PICK] = "Snowdrift Gift", "Carol Gift", "Winter Star Gift",
      [EVT_REVEAL] = "The Snowdrift Gift!\nSwinub, holding a NeverMeltIce.", "The Carol Gift!\nSmoochum, holding an Expert Belt.", "The Winter Star Gift!\nA shiny Snorunt, holding a Focus Sash.",
      [EVT_REVEALB] = "Level 36, Adamant nature,\nability Snow Cloak.", "Level 36, Timid nature,\nability Oblivious.", "Level 36, Timid nature,\nability Inner Focus.",
      [EVT_MOVES] = "It knows AncientPower, Earthquake,\nIce Shard and Rock Slide.", "It knows Fake Out, Wish,\nIce Beam and Psychic.", "It knows Spikes, Ice Beam,\nShadow Ball and Protect." },
    .huntAll = 1,
    .reward = { { 53, 1, 0, "PP Max", "A quarter of the ornaments!\nYou got a PP Max." }, { 0, 0, XMAS_OUT_ELF, "Elf outfit", 0 },
                { 50, 5, 0, "5 Rare Candy", "Three quarters of them!\nYou got 5 Rare Candy." }, { 0, 0, XMAS_OUT_SNOWMAN, "Snowman outfit", 0 } },
    .things = "ORNAMENTS", .complete = "Your tree is", .outfit = { "Santa", "Elf", "Snowman" } },
};
