"""Lay out a Linux Unity 2017.4 game's data as an Android Mono player's assets/bin/Data.
usage: prepare.py GAME_DATA UNITY_ANDROID_SUPPORT OUT_ASSETS"""
import os, shutil, struct, sys
game, unity, out = sys.argv[1:4]
data = os.path.join(out, 'bin', 'Data')
if os.path.isdir(data): shutil.rmtree(data)
skip_top = {'Plugins', 'Mono', 'x86', 'x86_64'}
for root, dirs, files in os.walk(game):
    rel = os.path.relpath(root, game)
    if rel.split(os.sep)[0] in skip_top: continue
    for f in files:
        if f.endswith('.mdb') or f == 'output_log.txt': continue
        dst = os.path.join(data, rel, f)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(os.path.join(root, f), dst)
# Android builds of the engine assemblies replace the Linux ones.
am = os.path.join(unity, 'Variations', 'mono', 'Managed')
n = 0
for f in os.listdir(am):
    if f.endswith('.dll') and os.path.exists(os.path.join(data, 'Managed', f)):
        shutil.copy2(os.path.join(am, f), os.path.join(data, 'Managed', f)); n += 1
print('replaced', n, 'engine assemblies')
# Mono's machine.config where the Android player looks for it.
mc = os.path.join(game, 'Mono', 'etc', 'mono', '2.0', 'machine.config')
os.makedirs(os.path.join(data, 'Managed', 'mono', '2.0'), exist_ok=True)
shutil.copy2(mc, os.path.join(data, 'Managed', 'mono', '2.0', 'machine.config'))
# The Android player's own built-in resources: it loads them from the Data folder itself (without them it can't even
# load its error shader and crashes); Resources/ gets the same file in place of the desktop one.
for dst in (os.path.join(data, 'unity default resources'), os.path.join(data, 'Resources', 'unity default resources')):
    shutil.copy2(os.path.join(unity, 'Data', 'unity default resources'), dst)
# Retarget serialized files (format v17: 20-byte header, version string, int32 target) to Android (13).
def retarget(path):
    with open(path, 'r+b') as fh:
        h = fh.read(256)
        ver = struct.unpack_from('>I', h, 8)[0]
        if not 9 <= ver <= 21: return False
        little = h[16] == 0
        off = h.index(b'\0', 20) + 1
        fmt = '<i' if little else '>i'
        old = struct.unpack_from(fmt, h, off)[0]
        if old == 13: return True
        fh.seek(off); fh.write(struct.pack(fmt, 13))
        print(f'  {os.path.relpath(path, data)}: v{ver} target {old} -> 13')
        return True
for f in ['globalgamemanagers', 'globalgamemanagers.assets', 'level0', 'resources.assets', 'sharedassets0.assets',
          os.path.join('Resources', 'unity_builtin_extra')]:
    retarget(os.path.join(data, f))
