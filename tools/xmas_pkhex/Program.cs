// Christmas in Johto: PKHeX legality of the three gifts.
//   dotnet run                          model records with the field values hook 0348 writes, for a made-up trainer
//   dotnet run -- table gifts.txt       every gift and item of the event table (event_defs.h), as printed by tools/event_check.sh
//   dotnet run -- file.pk4 [...]        real records extracted from a test save
//   dotnet run -- save.sav              every party/box Delibird, Stantler and Eevee in a test save
// Trainer names and ids are never printed. Exit code 1 if anything is not legal.
using PKHeX.Core;

int bad = 0;
if (args.Length == 3 && args[0] == "gift-to-party")
{   // test helper: copy a save and put the box Delibird/Stantler/Eevee into party slot 2 (index 1), never the live save
    var raw = File.ReadAllBytes(args[1]);
    if (!SaveUtil.TryGetSaveFile(raw, out var sv)) { Console.WriteLine("not a save"); return 2; }
    var gift = sv.BoxData.FirstOrDefault(pk => pk.Species is 225 or 234 or 133 && !pk.IsEgg);
    if (gift == null) { Console.WriteLine("no gift in a box"); return 2; }
    sv.SetPartySlotAtIndex(gift.Clone(), 1);
    File.WriteAllBytes(args[2], sv.Write().ToArray());
    Console.WriteLine($"gift species {gift.Species} now in party slot 2");
    return 0;
}
if (args.Length == 3 && args[0] == "fill-party")
{   // test helper: copy a save and fill the party to 6 with copies of slot 1 (never the live save)
    var raw = File.ReadAllBytes(args[1]);
    if (!SaveUtil.TryGetSaveFile(raw, out var sv)) { Console.WriteLine("not a save"); return 2; }
    var first = sv.GetPartySlotAtIndex(0);
    for (int i = sv.PartyCount; i < 6; i++) sv.SetPartySlotAtIndex(first.Clone(), i);
    File.WriteAllBytes(args[2], sv.Write().ToArray());
    Console.WriteLine($"party now {sv.PartyCount}");
    return 0;
}
if (args.Length == 3 && args[0] == "field-kit")
{   // test helper: copy a save, give Bicycle and Old Rod, all Johto and Kanto badges, and Surf on the first party Pokemon (never the live save)
    var raw = File.ReadAllBytes(args[1]);
    if (!SaveUtil.TryGetSaveFile(raw, out var sv)) { Console.WriteLine("not a save"); return 2; }
    var names = GameInfo.Strings.itemlist;
    for (int q = 0; q < names.Length; q++) if (names[q].Contains("ike") || names[q].Contains("icycle")) Console.WriteLine($"  candidate {q} {names[q]}");
    foreach (var want in new[] { "Bike", "Old Rod" })
    {
        int idx = Array.IndexOf(names, want);
        InventoryPouch pouch = null; foreach (var p in sv.Inventory.Pouches) if (p.Type == InventoryType.KeyItems) pouch = p;
        InventoryItem slot = null, empty = null;
        foreach (var i in pouch.Items) { if (i.Index == idx) slot = i; if (empty == null && (i.Index == 0 || i.Count == 0)) empty = i; }
        if (slot == null) { slot = empty; slot.Index = idx; }
        slot.Count = 1;
        Console.WriteLine($"{want}: item {idx}");
    }
    var hs = (SAV4HGSS)sv; hs.Badges = 0xFF; hs.Badges16 = 0xFF;
    var pk = sv.GetPartySlotAtIndex(0); pk.Move4 = 57; pk.Move4_PP = 15; sv.SetPartySlotAtIndex(pk, 0);
    File.WriteAllBytes(args[2], sv.Write().ToArray());
    Console.WriteLine("kit written");
    return 0;
}
if (args.Length == 2 && args[0] == "table")
{
    var st = GameInfo.GetStrings("en");
    foreach (var l in File.ReadAllLines(args[1]))
    {
        var f = l.Split(' ');
        if (f[0] == "item") { Console.WriteLine($"        {f[1]} {f[2]}: {st.itemlist[int.Parse(f[3])]} x{f[4]}"); continue; }
        var n = f.Skip(2).Select(int.Parse).ToArray();
        var pk = Model((ushort)n[0], (byte)n[1], (Nature)n[2], n[3], n[4] != 0, (ushort)n[5], [(ushort)n[6], (ushort)n[7], (ushort)n[8], (ushort)n[9]]);
        bad += Check($"{f[1]} {st.specieslist[n[0]]} ({st.abilitylist[pk.Ability]}, {st.itemlist[n[5]]}; {string.Join(", ", n.Skip(6).Select(m => st.movelist[m]))})", pk);
    }
    return bad == 0 ? 0 : 1;
}
if (args.Length == 0)
{
    bad += Check("Delibird", Model(225, 36, Nature.Jolly, 0, false, 1, [252, 8, 420, 332]));
    bad += Check("Stantler (Sucker Punch, level 36)", Model(234, 36, Nature.Adamant, 0, false, 234, [224, 216, 89, 389]));
    bad += Check("Eevee (shiny)", Model(133, 36, Nature.Timid, 1, true, 229, [273, 281, 226, 216]));
    int met = LevelOneVerdict();
    Console.WriteLine($"control: hatched Eevee with Met Level 1 instead of 0 -> {(met == 0 ? "legal" : "ILLEGAL")}");
}
foreach (var path in args)
{
    var data = File.ReadAllBytes(path);
    if (data.Length is 136 or 236) { bad += Check(Path.GetFileName(path), new PK4(data)); continue; }
    if (!SaveUtil.TryGetSaveFile(data, out var sav)) { Console.WriteLine("not a save or pk4: " + path); bad++; continue; }
    int n = 0;
    var partyPks = sav.PartyData.ToList();
    Console.WriteLine($"party size {partyPks.Count}: " + string.Join(",", partyPks.Select(x => x.Species)));
    foreach (var (pk, where) in partyPks.Select(p => (p, "party")).Concat(sav.BoxData.Select(p => (p, "box"))))
        if (pk.Species is 225 or 234 or 133 && !pk.IsEgg) { n++; bad += Check($"{Path.GetFileName(path)} #{n} in {where} species {pk.Species}", pk); }
    Console.WriteLine($"{n} candidate(s) in save");
    var names = GameInfo.GetStrings("en").itemlist;
    foreach (var pouch in sav.Inventory.Pouches)
        foreach (var it in pouch.Items)
            if (it.Count > 0 && (it.Index == 497 || it.Index == 1 || it.Index == 53 || it.Index == 50)) Console.WriteLine($"bag {pouch.Type}: {names[it.Index]} x{it.Count}");
}
return bad == 0 ? 0 : 1;

static PK4 Model(ushort species, byte level, Nature nature, int abilityBit, bool shiny, ushort item, ushort[] moves, byte metLevel = 0)
{
    var pk = new PK4 { Species = species, TID16 = 12345, SID16 = 54321, OriginalTrainerName = "TEST", OriginalTrainerGender = 0,
        Version = GameVersion.SS, Language = (int)LanguageID.English, Ball = (byte)Ball.Poke };
    var rnd = new Random(2026);
    do pk.PID = (uint)rnd.NextInt64(1, 1L << 32);
    while (pk.PID % 25 != (uint)nature || (pk.PID & 1) != abilityBit || pk.IsShiny != shiny || !PidOk(species, pk.PID));
    pk.Gender = EntityGender.GetFromPID(species, pk.PID);
    pk.RefreshAbility(abilityBit);
    pk.IV_HP = 21; pk.IV_ATK = 17; pk.IV_DEF = 9; pk.IV_SPA = 14; pk.IV_SPD = 26; pk.IV_SPE = 30;
    pk.CurrentLevel = level;
    pk.EggLocation = Locations.Daycare4; pk.MetLocation = 134; // Goldenrod City
    pk.MetLevel = metLevel;
    pk.EggMetDate = new DateOnly(2026, 12, 25); pk.MetDate = new DateOnly(2026, 12, 25);
    pk.SetMoves(moves); pk.HealPP();
    pk.OriginalTrainerFriendship = 220; pk.HeldItem = item;
    pk.Nickname = SpeciesName.GetSpeciesNameGeneration(species, 2, 4);
    pk.ResetPartyStats(); pk.RefreshChecksum();
    return pk;
}
// same rule as Ev_PidOk in platform/xmas.c, which the game uses for the real gift
static bool PidOk(ushort species, uint pid) => species switch { 478 or 413 => (pid & 0xFF) < 127, 475 or 414 => (pid & 0xFF) >= 127, 416 => (pid & 0xFF) < 31, _ => true };
static int LevelOneVerdict() => new LegalityAnalysis(Model(133, 36, Nature.Timid, 1, true, 229, [273, 281, 226, 216], 1)).Valid ? 0 : 1;
static int Check(string name, PKM pk)
{
    var la = new LegalityAnalysis(pk);
    Console.WriteLine($"{(la.Valid ? "LEGAL  " : "ILLEGAL")} {name}: level {pk.CurrentLevel}, {pk.Nature}, ability {pk.Ability}, shiny {pk.IsShiny}, met level {pk.MetLevel}, met {pk.MetLocation}, egg {pk.EggLocation}, ball {pk.Ball}, encounter {la.EncounterMatch.GetType().Name}");
    if (!la.Valid)
        foreach (var line in la.Report().Split('\n')) Console.WriteLine("    " + line);
    return la.Valid ? 0 : 1;
}
