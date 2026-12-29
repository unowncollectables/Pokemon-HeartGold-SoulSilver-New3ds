/* The seasonal events, one entry each. This table is the whole event: dates, gifts, every line the game says, the hunt, the rewards and the
 * names on the tree page. A new event is a new entry here plus its art (docs/EVENTS.md); no game hook and no pspoke patch changes.
 * Included by xmas.c only. Ids are the game's own numbers (species, items, moves); tools/event_check.sh prints their names and checks the
 * gifts with PKHeX. Text: two lines of at most 40 characters, only letters, digits, space and . , ! ? ' - : / (tools/xmas_test.c checks it).
 * NEVER reorder entries, reuse a key, or change the hunt ids of an event that has run: the progress file on the SD card depends on them. */
enum { NAT_ADAMANT = 3, NAT_TIMID = 10, NAT_JOLLY = 13, NAT_MODEST = 15 };
/* ids of tools/xmas_ids_golden.txt as mask bytes: 5, 6, 16-26, 30 */
#define EV_HUNT_VALENTINE { 0x60, 0x00, 0xFF, 0x47 }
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
    .giftOutfit = 0,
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
    .reward = { { 93, 5, 0, "Heart Scales", "A quarter of the hearts!\nYou got 5 Heart Scales." }, { 51, 3, 0, "3 PP Up", "Half of the hearts!\nYou got 3 PP Ups." },
                { 50, 3, 0, "3 Rare Candy", "Three quarters of them!\nYou got 3 Rare Candy." }, { 53, 1, 0, "PP Max", "You found every heart!\nYou got a PP Max." } },
    .things = "HEARTS", .complete = "Your wreath is", .outfit = { 0, 0, 0 } },
};
