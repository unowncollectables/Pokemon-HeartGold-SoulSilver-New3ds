# ss3ds: devkitARM's 3dsx.ld plus SoulSilver's per-overlay data/bss output sections (.ssov.N.data / .ssov.N.bss,
# made by pspoke's build_registry.py), each with the ss_ov_N_{data,bss}_{start,end} symbols overlay.c reads.
# pspoke puts the same sections into the PSP linker script; Platinum's mkld.py does this for Platinum's overlays.
# usage: mkld_ss.py 3dsx.ld ranges.h out.ld
import re, sys
ld, ranges, out = sys.argv[1:4]
s = open(ld).read()
n = sorted({int(x) for x in re.findall(r'ss_ov_(\d+)_data_start', open(ranges).read())})
if not n: sys.exit('mkld_ss: no overlays in ' + ranges)
# mi_hwaddr.c redirects 0x027ffc00..0x027fffff to DS system RAM, even
# for native pointers. Run 1119 put oamCache_ there, so sprite clears
# missed their target and ran into palette RAM. Keep this window empty.
# Defer two large SDK loader buffers so the gap costs ~150 KiB today.
# Both halves stay in the normal zeroed BSS. Fail the link if the low
# half grows into the window instead of silently shipping another overlap.
bss = '*(.bss.*)'
if s.count(bss) != 1:
    sys.exit('mkld_ss: cannot locate BSS in ' + ld)
# 2026-12-19: Battle area (PR 641, ~200 KiB more code) pushed the low half past
# the window (run on bb6024d failed this assert). The log ring (logring.c,
# 640 KiB of plain native buffers: ring + detail ring) now goes above the
# gap too. That leaves several hundred KiB of room below the window.
s = s.replace(bss, '''*(EXCLUDE_FILE (*g2d_NOB_load.c.o *g2d_NCL_load.c.o */full/build/logring.o) .bss.*)
        __ss_low_bss_end = ABSOLUTE(.);
        . = MAX(ABSOLUTE(.), 0x02800000);
        *(.bss.*)''')
# 2026-12-30: the seasonal events' outfit tables (PR 665, ~540 KiB of code data)
# push the low half up again. Two more plain native buffers go above the gap:
# the ROM read cache (romfs.o, 513 KiB) and the wide screen work area
# (widecomp.o, 432 KiB). The room left below the window is unused memory, so
# do not move more than a build needs.
s = s.replace('*/full/build/logring.o', '*/full/build/logring.o */full/build/widecomp.o *romfs.o', 1)
s += '''
ASSERT(__ss_low_bss_end <= 0x027ffc00,
       "BSS overlaps DS system RAM; move more buffers above 0x02800000 in mkld_ss.py")
'''
sec = []
for kind in ('data', 'bss'):
    for i in n:
        p = f'ss_ov_{i}_{kind}'
        sec.append(f'\t.ssov.{i}.{kind} ' + ('(NOLOAD) ' if kind == 'bss' else '') +
                   f': ALIGN(16) {{ {p}_start = .; KEEP(*(.ssov.{i}.{kind}*)) {p}_end = .; }}')
i = s.index('\t.tdata : ALIGN(4)')
open(out, 'w').write(s[:i] + '\n'.join(sec) + '\n' + s[i:])
print(f'mkld_ss: {len(n)} overlays')
