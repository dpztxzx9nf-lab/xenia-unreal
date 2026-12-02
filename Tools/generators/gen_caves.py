# Caves: SDF tunnels + chambers carved under the terrain, meshed with marching cubes.
# Writes SM_Cave0..2.gltf (walls + the ground patch around each mouth), a holed SM_Terrain.gltf,
# assets/caves.json (for BuildSlice) and Source/Xenia/XeniaCaveData.h (for the game).
# Authored frame: glTF (x, y-up, z) in meters.  In Unreal: X = x*100, Y = z*100, Z = y*100.
import numpy as np, json, math, os, sys
from skimage.measure import marching_cubes
sys.argv = [sys.argv[0]]
ROOT = os.environ.get('XENIA_SLICE_ROOT', os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..')))
exec(open(os.path.join(ROOT, 'gen_meshes.py')).read().split('# ---- rocks')[0])   # write_gltf, smooth_normals, fbm3
H = np.load(os.path.join(ROOT, 'assets/terrain_h.npy')); N = H.shape[0]; S = 300.0; STEP = S / (N - 1)

def h_tri(x, z):
    """exact height of the triangulated terrain (same split as the mesh: tris (a,c,b),(b,c,d))"""
    x = np.asarray(x, float); z = np.asarray(z, float)
    fi = np.clip((x + S/2) / STEP, 0, N - 1.0001); fj = np.clip((z + S/2) / STEP, 0, N - 1.0001)
    i = np.floor(fi).astype(int); j = np.floor(fj).astype(int); u = fi - i; v = fj - j
    ha = H[j, i]; hb = H[j, i+1]; hc = H[j+1, i]; hd = H[j+1, i+1]
    lo = ha + u*(hb-ha) + v*(hc-ha)
    hi = hd + (1-u)*(hc-hd) + (1-v)*(hb-hd)
    return np.where(u + v <= 1, lo, hi)

# ---------------------------------------------------------------- cave layouts
# path: list of (x, z, radius); floors fall linearly (by arc length) from the ground at the mouth to `floor`.
CAVES = [
    dict(name='Glimmer Hollow', path=[(16,-12,3.6),(22,-12,3.6),(30,-8,3.6),(40,-10,3.8),(47,-17,4.0)], floor=-14.0,
         chambers=[dict(c=(55,-23), r=(10,5.2,8.5), floor=-14.0)], nest=0),
    dict(name='Ember Warren', path=[(-22,10,3.6),(-28,8,3.6),(-36,3,3.6),(-46,6,3.8),(-54,-1,3.8),(-58,-11,4.0)], floor=-17.0,
         chambers=[dict(c=(-55,-22), r=(11,6,9.5), floor=-17.0), dict(c=(-49,-31), r=(10,5.4,8.5), floor=-30.5)],
         shaft=dict(c=(-49,-29), r=2.5, top=-15.5, bottom=-29.0), nest=0),
    dict(name='The Throat', path=[(8,26,3.8),(8,32,3.8),(14,40,3.8),(10,50,3.8),(0,56,3.8),(-12,58,3.9),(-22,64,4.0),(-26,74,4.0),(-18,82,4.2)], floor=-27.0,
         chambers=[dict(c=(-5,87), r=(14,7.5,11), floor=-27.0)], nest=0),
]

def build_segments(cv):
    P = cv['path']
    mouth = P[1]
    gm = float(h_tri(mouth[0], mouth[1]))
    # arc length from the mouth
    L = [0.0]
    for a, b in zip(P[1:], P[2:]): L.append(L[-1] + math.hypot(b[0]-a[0], b[1]-a[1]))
    total = L[-1]
    # a steep ramp for the first 14 m gets the roof under the ground quickly (short entrance trench)
    drop = (gm - 0.25) - cv['floor']
    s2 = (drop - 16*0.5) / (total - 16)
    floors = [gm + 0.6] + [gm - 0.25 - min(l, 16)*0.5 - max(l - 16, 0)*s2 for l in L]
    cv['slope2'] = s2
    rr = [min(p[2], 3.1) if i < 3 else p[2] for i, p in enumerate(P)]
    nodes = [(p[0], fl + 0.55*r, p[1], r, fl) for p, fl, r in zip(P, floors, rr)]
    cv['slope'] = (gm - cv['floor']) / total
    cv['mouth'] = (mouth[0], gm, mouth[1])
    cv['nodes'] = nodes
    return nodes

def sdf_cave(cv, X, Y, Z):
    d = np.full(X.shape, 1e9)
    nodes = cv['nodes']
    for a, b in zip(nodes[:-1], nodes[1:]):
        A = np.array(a[:3]); B = np.array(b[:3]); AB = B - A
        t = np.clip(((X-A[0])*AB[0] + (Y-A[1])*AB[1] + (Z-A[2])*AB[2]) / AB.dot(AB), 0, 1)
        r = a[3] + (b[3]-a[3])*t; fl = a[4] + (b[4]-a[4])*t
        dist = np.sqrt((X-A[0]-AB[0]*t)**2 + (Y-A[1]-AB[1]*t)**2 + (Z-A[2]-AB[2]*t)**2) - r
        d = np.minimum(d, np.maximum(dist, fl - Y))
    # last node blends into the first chamber; chambers are flattened ellipsoids
    for ch in cv['chambers']:
        cx, cz = ch['c']; rx, ry, rz = ch['r']; fl = ch['floor']; cy = fl + 0.45*ry
        q = np.sqrt(((X-cx)/rx)**2 + ((Y-cy)/ry)**2 + ((Z-cz)/rz)**2)
        de = (q - 1) * min(rx, ry, rz)
        d = np.minimum(d, np.maximum(de, fl - Y))
    if 'shaft' in cv:
        sh = cv['shaft']; cx, cz = sh['c']
        ds = np.sqrt((X-cx)**2 + (Z-cz)**2) - sh['r']
        ds = np.maximum(ds, np.maximum(Y - sh['top'], sh['bottom'] - Y))
        d = np.minimum(d, ds)
    return d

def noise(X, Y, Z, seed):
    P = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)
    n = 0.55*fbm3(P/3.2 + seed, 3) + 0.22*fbm3(P/1.1 + seed*2, 2)
    return n.reshape(X.shape)

VOX = 0.5
cave_meshes = []; cut_cells = np.zeros((N-1, N-1), bool)
for k, cv in enumerate(CAVES):
    nodes = build_segments(cv)
    pts = [(n[0], n[1], n[2]) for n in nodes] + [(ch['c'][0], ch['floor'], ch['c'][1]) for ch in cv['chambers']]
    rads = [n[3] for n in nodes] + [max(ch['r']) for ch in cv['chambers']]
    lo = np.min([np.array(p) - r - 3 for p, r in zip(pts, rads)], 0); hi = np.max([np.array(p) + r + 3 for p, r in zip(pts, rads)], 0)
    xs = np.arange(lo[0], hi[0], VOX); zs = np.arange(lo[2], hi[2], VOX)
    hmax = h_tri(*np.meshgrid(xs, zs)).max()
    ys = np.arange(lo[1] - 2, max(hi[1], hmax) + 2, VOX)
    X, Y, Z = np.meshgrid(xs, ys, zs, indexing='ij')
    dc = sdf_cave(cv, X, Y, Z)
    # organic walls; floors stay walkable (noise fades out near the floor plane)
    dc = dc + noise(X, Y, Z, 11.0 + k*7) * 1.0
    hs = h_tri(X, Z)
    solid = np.maximum(Y - hs, -dc)            # rock = below ground and outside the cave
    # roof check: cave interior must stay >= 1.5 m under the surface except at the mouth
    inside = dc < 0
    near_mouth = np.hypot(X - cv['mouth'][0], Z - cv['mouth'][2]) < 15
    bad = inside & (Y > hs - 1.5) & ~near_mouth
    print(cv['name'], 'grid', X.shape, 'slope %.2f/%.2f' % (cv['slope'], cv['slope2']), 'roof violations', int(bad.sum()))
    v, f, _, _ = marching_cubes(solid, 0.0, spacing=(VOX, VOX, VOX))
    v = v + np.array([xs[0], ys[0], zs[0]])
    # orient: face normals should point out of the rock (toward increasing `solid`)
    fn = np.cross(v[f[:,1]] - v[f[:,0]], v[f[:,2]] - v[f[:,0]])
    c = v[f].mean(1)
    g = np.stack(np.gradient(solid, VOX), -1)
    ci = np.clip(np.round((c - [xs[0], ys[0], zs[0]]) / VOX).astype(int), 0, np.array(solid.shape) - 1)
    gc = g[ci[:,0], ci[:,1], ci[:,2]]
    if (np.einsum('ij,ij->i', fn, gc) < 0).mean() > 0.5: f = f[:, [0, 2, 1]]
    # terrain cells this cave opens up (cave interior reaches the surface)
    gi = np.arange(N); gx = -S/2 + gi*STEP
    for j in range(N-1):
        for i in range(N-1):
            x0, z0 = gx[i], gx[j]
            if x0 < lo[0]-2 or x0 > hi[0]+2 or z0 < lo[2]-2 or z0 > hi[2]+2: continue
            sx, sz = np.meshgrid(np.linspace(x0, x0+STEP, 4), np.linspace(z0, z0+STEP, 4))
            sy = h_tri(sx, sz)
            dd = sdf_cave(cv, sx, sy - 0.3, sz) + noise(sx, sy - 0.3, sz, 11.0 + k*7) * 1.0
            if (dd < 0.6).any(): cut_cells[j, i] = True
    cv['v'] = v; cv['f'] = f; cv['lo'] = lo; cv['hi'] = hi
    cave_meshes.append(cv)

# keep the ground part of each cave mesh only over cut cells (+1 cell overlap); the terrain grid covers the rest
dil = cut_cells.copy()
dil[1:, :] |= cut_cells[:-1, :]; dil[:-1, :] |= cut_cells[1:, :]; dil[:, 1:] |= cut_cells[:, :-1]; dil[:, :-1] |= cut_cells[:, 1:]
for k, cv in enumerate(cave_meshes):
    v, f = cv['v'], cv['f']
    c = v[f].mean(1)
    on_ground = np.abs(c[:,1] - h_tri(c[:,0], c[:,2])) < 0.3
    ci = np.clip(((c[:,0] + S/2) / STEP).astype(int), 0, N-2); cj = np.clip(((c[:,2] + S/2) / STEP).astype(int), 0, N-2)
    keep = ~on_ground | dil[cj, ci]
    f = f[keep]
    used = np.unique(f); remap = -np.ones(len(v), int); remap[used] = np.arange(len(used))
    v = v[used]; f = remap[f]
    nrm = smooth_normals(v, f)
    write_gltf('SM_Cave%d' % k, v, nrm, np.stack([v[:,0]/4, v[:,2]/4], 1), f)
    print('  cut cells total', int(cut_cells.sum()))

# holed terrain
xs = np.linspace(-S/2, S/2, N); Xg, Zg = np.meshgrid(xs, xs)
pos = np.stack([Xg.ravel(), H.ravel(), Zg.ravel()], 1)
tri = []
for j in range(N-1):
    for i in range(N-1):
        if cut_cells[j, i]: continue
        a = j*N+i; b = a+1; c = a+N; d = c+1
        tri += [(a, c, b), (b, c, d)]
tri = np.array(tri)
write_gltf('SM_Terrain', pos, smooth_normals(pos, tri), np.stack([Xg.ravel()/4, Zg.ravel()/4], 1), tri)

# ---------------------------------------------------------------- gameplay points (Unreal cm)
rng2 = np.random.default_rng(7)
def ue(x, y, z): return (round(x*100), round(z*100), round(y*100))
def inside(cv, x, y, z):
    return float(sdf_cave(cv, np.array([x]), np.array([y]), np.array([z]))[0]) < -0.8
out = []
for k, cv in enumerate(cave_meshes):
    nodes = cv['nodes']
    lights = []; ores = []
    # crystal lights along the tunnel, alternating walls, ~9 m apart; every second spot gets ore on the opposite wall
    acc = 6.0; side = 1; n = 0
    for a, b in zip(nodes[1:-1], nodes[2:]):
        seg = math.hypot(b[0]-a[0], b[2]-a[2]); t = 0.0
        while t < seg:
            if acc <= 0:
                u = t/seg; x = a[0]+(b[0]-a[0])*u; z = a[2]+(b[2]-a[2])*u; fl = a[4]+(b[4]-a[4])*u; r = a[3]
                nx, nz = -(b[2]-a[2])/seg, (b[0]-a[0])/seg
                lights.append(ue(x + nx*side*r*0.55, fl + 1.0, z + nz*side*r*0.55))
                if n % 2 == 1: ores.append(ue(x - nx*side*r*0.5, fl + 1.0, z - nz*side*r*0.5))
                side = -side; acc = 9.0; n += 1
            t += 1.0; acc -= 1.0
    chambers = []
    for ch in cv['chambers']:
        cx, cz = ch['c']; rx, ry, rz = ch['r']
        chambers.append(ue(cx, ch['floor'] + 1.0, cz))
        placed = 0
        for _ in range(200):
            a = rng2.uniform(0, 2*math.pi); rr = rng2.uniform(0.35, 0.72)
            x, z = cx + math.cos(a)*rx*rr, cz + math.sin(a)*rz*rr
            if not inside(cv, x, ch['floor'] + 1.2, z): continue
            p = ue(x, ch['floor'] + 1.0, z)
            if all(math.dist(p[:2], q[:2]) > 450 for q in ores) and math.dist(p[:2], (cx*100, cz*100)) > 250:
                ores.append(p); placed += 1
                if placed >= 4: break
        for _ in range(60):
            a = rng2.uniform(0, 2*math.pi); x, z = cx + math.cos(a)*rx*0.8, cz + math.sin(a)*rz*0.8
            if inside(cv, x, ch['floor'] + 1.2, z): lights.append(ue(x, ch['floor'] + 1.0, z)); break
    d = dict(name=cv['name'], mouth=ue(*cv['mouth']), mouth_yaw=math.degrees(math.atan2(cv['path'][2][1]-cv['path'][1][1], cv['path'][2][0]-cv['path'][1][0])),
             chambers=chambers, lights=lights, ores=ores, bounds=[ue(*cv['lo']), ue(*cv['hi'])],
             path=[ue(nd[0], nd[4] + 0.3, nd[2]) for nd in nodes] + [chambers[0]])
    # nest in the first chamber (deepest chamber for the shaft cave's lower pocket stays quiet)
    d['nest'] = chambers[0]
    if 'shaft' in cv:
        sh = cv['shaft']
        d['plug'] = ue(sh['c'][0], cv['chambers'][0]['floor'], sh['c'][1]); d['plug_r'] = sh['r']*100
        d['updraft'] = ue(sh['c'][0], cv['chambers'][1]['floor'], sh['c'][1]); d['updraft_h'] = (cv['chambers'][0]['floor'] - cv['chambers'][1]['floor'])*100
    out.append(d)
    print(cv['name'], 'mouth', d['mouth'], 'lights', len(lights), 'ores', len(ores))
json.dump(out, open(os.path.join(ROOT, 'assets/caves.json'), 'w'), indent=1)

# C++ table
def v3(p): return 'FVector(%d, %d, %d)' % tuple(p)
L = ['// generated by gen_caves.py - do not edit', '#pragma once', '#include "CoreMinimal.h"', '', 'namespace XeniaCaveData', '{']
L.append('\tconstexpr int32 NumCaves = %d;' % len(out))
for k, d in enumerate(out):
    L.append('\tstatic const FVector Lights%d[] = { %s };' % (k, ', '.join(v3(p) for p in d['lights'])))
    L.append('\tstatic const FVector Ores%d[] = { %s };' % (k, ', '.join(v3(p) for p in d['ores'])))
    L.append('\tstatic const FVector Path%d[] = { %s };' % (k, ', '.join(v3(p) for p in d['path'])))
L.append('\tstruct FCave { const TCHAR* Name; FVector Mouth; float MouthYaw; FVector Nest; FVector Chamber; const FVector* Lights; int32 NumLights; const FVector* Ores; int32 NumOres; bool bPlug; FVector Plug; float PlugR; FVector Updraft; float UpdraftH; const FVector* Path; int32 NumPath; };')
L.append('\tstatic const FCave Caves[NumCaves] = {')
for k, d in enumerate(out):
    plug = 'plug' in d
    L.append('\t\t{ TEXT("%s"), %s, %.1ff, %s, %s, Lights%d, %d, Ores%d, %d, %s, %s, %.1ff, %s, %.1ff, Path%d, %d },' % (
        d['name'], v3(d['mouth']), d['mouth_yaw'], v3(d['nest']), v3(d['chambers'][-1]), k, len(d['lights']), k, len(d['ores']),
        'true' if plug else 'false', v3(d.get('plug', (0,0,0))), d.get('plug_r', 0), v3(d.get('updraft', (0,0,0))), d.get('updraft_h', 0), k, len(d['path'])))
L.append('\t};')
L.append('}')
open(os.path.join(ROOT, 'Source/Xenia/XeniaCaveData.h'), 'w').write('\n'.join(L) + '\n')
print('wrote XeniaCaveData.h')
