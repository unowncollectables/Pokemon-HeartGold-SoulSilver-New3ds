#!/usr/bin/env python3
"""tools/xmas_manifest.py - Christmas in Johto ornament manifest from the REAL map headers and zone event data (read only).
usage: xmas_manifest.py <pokeheartgold decomp dir> <out dir>
Writes xmas_manifest.csv (tester-facing: never shown to players) and xmas_manifest.inc (C table for hook 0349).
One canonical map per logical location. Stable ids: the lower-case location name, never an index. A seed tile is a real tile from the zone event
data (a hidden item first: always a reachable ground tile; else an NPC or warp offset); the game side picks the nearest free walkable tile."""
import re, json, sys, os
dec, out = sys.argv[1], sys.argv[2]
t = open(os.path.join(dec, 'src/data/map_headers.h')).read()
parts = re.split(r'\n\s*\[(MAP_[A-Z0-9_]+)\] = \{', t)
maps = {}
for i in range(1, len(parts), 2):
    b = parts[i + 1].split('\n    },')[0]
    g = lambda k: (re.search(r'\.' + k + r' = ([A-Za-z0-9_]+)', b) or [0, ''])[1]
    maps[parts[i]] = dict(type=g('mapType'), sec=g('mapsec'), ev=g('eventsBank'), region=g('regionNo'))
zdir = os.path.join(dec, 'files/fielddata/eventdata/zone_event')
zfiles = {f[:3]: f for f in os.listdir(zdir) if f.endswith('.json')}
# canonical outdoor locations: the main map of each route and town; named exteriors that are plain outdoor areas.
# Excluded on purpose (documented): Battle Frontier, Frontier Access, Safari Zone, Pal Park, Sinjoh Ruins, Pokeathlon Dome, Bellchime Trail,
# secondary maps of a location (Route 2 East, Route 10 South, Route 16 East, ports, condominiums roof, bug contest copy, unused/dummy maps).
EXCL = {'MAP_EVERYWHERE', 'MAP_BELLCHIME_TOWER', 'MAP_RUINS_OF_ALPH_UNUSED', 'MAP_RUINS_OF_ALPH_UNUSED_2', 'MAP_SAFARI_ZONE_GATE', 'MAP_FIGHT_AREA_UNUSED_1',
        'MAP_BATTLE_FRONTIER', 'MAP_POKEATHLON_DOME', 'MAP_SS_AQUA_OLIVINE_PORT_EXTERIOR', 'MAP_SAFARI_ZONE_ENTRANCE_EXTERIOR', 'MAP_CELADON_CONDOMINIUMS_ROOF',
        'MAP_SS_AQUA_VERMILION_PORT_EXTERIOR', 'MAP_ROUTE_10_SOUTH', 'MAP_BATTLE_FRONTIER_FRONTIER_ACCESS', 'MAP_ROUTE_2_EAST', 'MAP_ROUTE_20_UNUSED',
        'MAP_ROUTE_16_EAST', 'MAP_NATIONAL_PARK_BUG_CATCHING_CONTEST', 'MAP_NATIONAL_PARK_UNUSED', 'MAP_MOUNT_MOON_SQUARE', 'MAP_MOUNT_MOON_SQUARE_CLEFAIRY_EVENT',
        'MAP_SINJOH_RUINS_EXTERIOR', 'MAP_UNUSED', 'MAP_PAL_PARK'}
# FIXED IDS (save safety): the id of an ornament is its slot in the ORIGINAL 72-entry list and never changes, because the sidecar stores progress by id.
# A map taken out of the hunt keeps its slot as an inactive entry (RETIRED); the total is the number of ACTIVE ids. Only ever append new maps.
# RETIRED = maps where the game's own placement (Azahar sweep, docs/CHRISTMAS.md) found no ornament tile reachable on foot (plain ground = behaviour 0 or sand).
RETIRED = {x for x in os.environ.get('XMAS_RETIRED', 'MAP_ROUTE_41,MAP_ROUTE_20,MAP_ROUTE_21,MAP_ROUTE_17').split(',') if x}
SEED = {'MAP_ROUTE_27': (858, 394), 'MAP_ROUTE_17': (1130, 400)}   # map -> (x, z): a better seed where the hidden-item tile is not on walkable land (chosen from the game's own sweep log)

import collections
shared = collections.Counter()
for f in zfiles.values():
    dd = json.load(open(os.path.join(zdir, f)))
    for k in ('bgs', 'objects', 'warps'):
        for e in {(e['x'], e['z']) for e in dd.get(k, [])}: shared[e] += 1
rows = []
for name, m in maps.items():
    if m['type'] not in ('MAP_TYPE_ROUTE', 'MAP_TYPE_CITY_TOWN') or name in EXCL: continue
    num = re.search(r'zone_event_(\d+)_', m['ev'])
    if not num or num.group(1) == '000': continue
    d = json.load(open(os.path.join(zdir, zfiles[num.group(1)])))
    seed = None; how = ''
    own = lambda e: shared[(e['x'], e['z'])] == 1  # a coordinate listed by two maps belongs to a neighbour: never a seed
    hid = [b for b in d.get('bgs', []) if b.get('type') == 2 and own(b)]
    if hid: b = hid[len(hid) // 2]; seed = (b['x'], b['z']); how = 'hidden item tile'
    elif [o for o in d.get('objects', []) if own(o)]: ob = [o for o in d['objects'] if own(o)]; o = ob[len(ob) // 2]; seed = (o['x'], o['z'] + 2); how = 'NPC +2'
    elif [w for w in d.get('warps', []) if own(w)]: w = [w for w in d['warps'] if own(w)][0]; seed = (w['x'], w['z'] + 2); how = 'warp +2'
    if not seed: print('NO SEED', name); continue
    key = name[4:].lower()
    if name in SEED: seed = SEED[name]; how = 'chosen from the sweep log'
    rows.append((key, 'johto' if m['region'] == 'MAP_REGION_JOHTO' else 'kanto', name, num.group(1), seed[0], seed[1], how))
rows.sort(key=lambda r: (r[1] != 'johto', r[3]))
ids = [r[0] for r in rows]
act = [0 if r[2] in RETIRED else 1 for r in rows]
gold = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'xmas_ids_golden.txt')).read().split()   # the 72 maps of the first test build, in id order
assert [r[2] for r in rows[:len(gold)]] == gold, 'FIXED IDS broken: the first %d ids must keep their maps (save safety); only append' % len(gold)
assert len(set(ids)) == len(ids) and 0 < len(rows) <= 128, (len(rows), 'ids not unique or N out of range')
assert len(set((r[2]) for r in rows)) == len(rows)
os.makedirs(out, exist_ok=True)
with open(os.path.join(out, 'xmas_manifest.csv'), 'w') as f:
    f.write('index,id,region,map,zone_event,seed_x,seed_z,seed_source,active\n')
    for i, r in enumerate(rows): f.write('%d,%s,%s,%s,%s,%d,%d,%s,%d\n' % ((i,) + r + (act[i],)))
with open(os.path.join(out, 'xmas_manifest.inc'), 'w') as f:
    f.write('/* generated by tools/xmas_manifest.py: %d ornaments. The index is the bit in the sidecar: only ever APPEND, never reorder or delete. */\n' % sum(act))
    f.write('#define SS3DS_XMAS_SLOTS %d  /* fixed id list size */\n#define SS3DS_XMAS_N %d       /* active ids = the total shown to the player */\nstatic const struct { u16 map; u16 x; u16 z; u8 active; } kXmasOrn[SS3DS_XMAS_SLOTS] = {\n' % (len(rows), sum(act)))
    for i, r in enumerate(rows): f.write('    { %s, %d, %d, %d }, /* id %d %s */\n' % (r[2], r[4], r[5], act[i], i, r[0]))
    f.write('};\n')
print(len(rows), 'ids;', sum(act), 'active;', sum(r[1] == 'johto' and a for r, a in zip(rows, act)), 'Johto,', sum(r[1] == 'kanto' and a for r, a in zip(rows, act)), 'Kanto')
