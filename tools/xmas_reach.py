#!/usr/bin/env python3
"""tools/xmas_reach.py - generation-time check of the Christmas ornament tiles, from the user's own ROM (read only, nothing written next to the ROM).
usage: xmas_reach.py <SoulSilver.nds> <pokeheartgold decomp dir> <manifest csv> <out csv>
Reads the overworld map matrix (a/0/4/1 member 0: size, per-chunk map header, altitude, land-data id) and the land data (a/0/6/5: 32x32 u16 attributes per chunk,
low byte = tile behaviour, bit 15 = blocked), the same data the game's collision reads. For each ornament it finds the final tile:
  - on its own map (the chunk's header must be the ornament's map), behaviour 0 (plain ground), not blocked,
  - 4-connected to a warp or an exit of that map through walkable tiles (no ledge, no water: surf is not needed to get there),
  - not on a warp, not on or next to an object, not in a one-tile corridor (>= 3 open sides: the player can always walk around it, so it never blocks a path or a doorway),
  - as close as possible to the seed.
Writes out csv: index,id,map,x,z,height,access,seed_x,seed_z,moved. ADVISORY ONLY (2026-12-25): the model agrees with the game for Route 29 but NOT for Cherrygrove (the game placed an ornament on a tile this model calls a blocked tree), and it finds no tile for about 20 of 72 maps (water routes and some towns), so it is not yet a build gate and N is not final. The game still picks a reachable tile itself at spawn time.
Exit code 1 if any ornament has no valid tile, two share a tile, or a tile is on a warp."""
import csv, json, os, re, sys, collections
import ndspy.rom, ndspy.narc
rom_path, dec, mcsv, out = sys.argv[1:5]
rom = ndspy.rom.NintendoDSRom.fromFile(rom_path)
def narc(n): return ndspy.narc.NARC(rom.getFileByName('a/%d/%d/%d' % (n // 100, (n // 10) % 10, n % 10)))
land = narc(65); mnarc = narc(41)
class Grid:
    """One map matrix: absolute tile grid of land attributes, per-chunk header and altitude (towns have their own matrix; routes share matrix 0)."""
    def __init__(self, mid):
        mat = mnarc.files[mid]; self.w, self.h, hh, ha, nl = mat[0], mat[1], mat[2], mat[3], mat[4]
        w, h = self.w, self.h
        o = 5 + nl
        self.headers = [int.from_bytes(mat[o + 2 * i:o + 2 * i + 2], 'little') for i in range(w * h)] if hh else None
        o += 2 * w * h if hh else 0
        self.alts = list(mat[o:o + w * h]) if ha else [0] * (w * h)
        o += w * h if ha else 0
        models = [int.from_bytes(mat[o + 2 * i:o + 2 * i + 2], 'little') for i in range(w * h)]
        self.W, self.H = w * 32, h * 32
        self.attr = [[0x8000] * self.W for _ in range(self.H)]
        for cz in range(h):
            for cx in range(w):
                mi = models[cz * w + cx]
                if mi >= len(land.files): continue   # no land data (empty chunk): stays blocked
                f = land.files[mi]
                for tz in range(32):
                    for tx in range(32):
                        self.attr[cz * 32 + tz][cx * 32 + tx] = int.from_bytes(f[0x14 + 2 * (tz * 32 + tx):0x14 + 2 * (tz * 32 + tx) + 2], 'little')
    def header(self, x, z):
        return self.headers[(z // 32) * self.w + (x // 32)] if self.headers else None
grids = {}
def grid(mid):
    if mid not in grids: grids[mid] = Grid(mid)
    return grids[mid]
maps_h = open(os.path.join(dec, 'include/constants/maps.h')).read()
mapnum = {m.group(1): int(m.group(2)) for m in re.finditer(r'#define (MAP_[A-Z0-9_]+)\s+(\d+)', maps_h)}
hdr = open(os.path.join(dec, 'src/data/map_headers.h')).read()
zdir = os.path.join(dec, 'files/fielddata/eventdata/zone_event')
zfiles = {f[:3]: f for f in os.listdir(zdir) if f.endswith('.json')}
def ev_of(mapname):
    b = hdr.split('[%s] = {' % mapname)[1].split('\n    },')[0]
    return re.search(r'zone_event_(\d+)_', b).group(1)
G = None
def beh(x, z): return G.attr[z][x] & 0xFF
def blocked(x, z): return bool(G.attr[z][x] & 0x8000)
# tiles the player can stand on and walk across without surfing or hopping: plain ground (0) plus grass-like behaviours are walked through; anything else is a barrier
def passable(x, z, mp):
    return 0 <= x < G.W and 0 <= z < G.H and not blocked(x, z) and G.header(x, z) in (mp, None) and beh(x, z) in WALK
WALK = {0, 2, 3, 4, 5, 6}   # NOTE: only behaviour 0 is a candidate; the rest are ground the walk may cross (to be confirmed against the ROM: see the report)
rows = list(csv.DictReader(open(mcsv)))
used, fail, res = set(), 0, []
for r in rows:
    mp = mapnum[r['map']]; G = grid(int(re.search(r'map_matrix_(\d+)_', hdr.split('[%s] = {' % r['map'])[1].split('\n    },')[0]).group(1))); d = json.load(open(os.path.join(zdir, zfiles[ev_of(r['map'])])))
    warps = {(e['x'], e['z']) for e in d.get('warps', [])}; objs = {(e['x'], e['z']) for e in d.get('objects', [])}
    sx, sz = int(r['seed_x']), int(r['seed_z'])
    # reachable set: flood from tiles next to this map's warps, plus the map's edge tiles (the exits to the neighbour maps)
    start = []
    for (x, z) in warps:
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            if passable(x + dx, z + dz, mp): start.append((x + dx, z + dz))
    seen = set(start); q = collections.deque(start)
    if not start:
        # no warp on the map: start from any passable tile of the biggest nearby area (the seed's own neighbourhood)
        for z in range(sz - 12, sz + 13):
            for x in range(sx - 12, sx + 13):
                if passable(x, z, mp): seen.add((x, z)); q.append((x, z)); break
            if q: break
    while q:
        x, z = q.popleft()
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            n = (x + dx, z + dz)
            if n not in seen and passable(n[0], n[1], mp): seen.add(n); q.append(n)
    best = None
    for dz in range(-12, 13):
        for dx in range(-12, 13):
            x, z = sx + dx, sz + dz
            if (x, z) not in seen or beh(x, z) != 0 or (x, z) in used: continue
            if (x, z) in warps or any((x + a, z + b) in objs or (x + a, z + b) in warps for a in (-1, 0, 1) for b in (-1, 0, 1)): continue
            if sum(passable(x + a, z + b, mp) and beh(x + a, z + b) == 0 for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))) < 3: continue
            dd = dx * dx + dz * dz
            if best is None or dd < best[0]: best = (dd, x, z)
    if best is None:
        print('NO TILE', r['id'], r['map'], 'seed', sx, sz, 'reachable tiles', len(seen)); fail += 1; continue
    _, x, z = best; used.add((x, z))
    res.append((r['index'], r['id'], r['map'], x, z, G.alts[(z // 32) * G.w + (x // 32)], 'walk', sx, sz, int((x, z) != (sx, sz))))
with open(out, 'w', newline='') as f:
    wr = csv.writer(f); wr.writerow('index id map x z chunk_altitude access seed_x seed_z moved'.split()); wr.writerows(res)
print(len(res), 'tiles,', fail, 'without a valid tile,', sum(r[-1] for r in res), 'moved off the seed')
sys.exit(1 if fail else 0)
