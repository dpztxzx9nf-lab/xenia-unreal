import numpy as np, json, base64, struct, math, os
import os
ROOT = os.environ.get('XENIA_SLICE_ROOT', os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..')))
OUT = os.path.join(ROOT, 'assets', 'mesh')
rng = np.random.default_rng(42)

def write_gltf(name, pos, nrm, uv, idx):
    pos = np.asarray(pos, np.float32); nrm = np.asarray(nrm, np.float32); uv = np.asarray(uv, np.float32); idx = np.asarray(idx, np.uint32).ravel()
    blobs = [pos.tobytes(), nrm.tobytes(), uv.tobytes(), idx.tobytes()]
    offs = np.cumsum([0] + [len(b) for b in blobs])[:-1]
    buf = b''.join(blobs)
    g = {"asset": {"version": "2.0", "generator": "xenia-gen"},
         "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}],
         "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3}]}],
         "buffers": [{"byteLength": len(buf), "uri": "data:application/octet-stream;base64," + base64.b64encode(buf).decode()}],
         "bufferViews": [{"buffer": 0, "byteOffset": int(offs[i]), "byteLength": len(blobs[i]), **({"target": 34963} if i == 3 else {"target": 34962})} for i in range(4)],
         "accessors": [
             {"bufferView": 0, "componentType": 5126, "count": len(pos), "type": "VEC3", "min": pos.min(0).tolist(), "max": pos.max(0).tolist()},
             {"bufferView": 1, "componentType": 5126, "count": len(nrm), "type": "VEC3"},
             {"bufferView": 2, "componentType": 5126, "count": len(uv), "type": "VEC2"},
             {"bufferView": 3, "componentType": 5125, "count": len(idx), "type": "SCALAR"}]}
    with open(os.path.join(OUT, name + '.gltf'), 'w') as f: json.dump(g, f)
    print(name, len(pos), 'verts', len(idx)//3, 'tris')

def smooth_normals(pos, tri):
    n = np.zeros_like(pos)
    fn = np.cross(pos[tri[:,1]] - pos[tri[:,0]], pos[tri[:,2]] - pos[tri[:,0]])
    for k in range(3): np.add.at(n, tri[:,k], fn)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)

def flat(pos, tri):
    p = pos[tri.ravel()]
    t = np.arange(len(p)).reshape(-1, 3)
    fn = np.cross(p[t[:,1]] - p[t[:,0]], p[t[:,2]] - p[t[:,0]])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-9)
    return p, np.repeat(fn, 3, axis=0), t

# ---- value noise
_perm = rng.permutation(512)
_grad = rng.random(512)
def vnoise3(p):
    p = np.asarray(p, np.float64)
    i = np.floor(p).astype(np.int64); f = p - i
    u = f*f*(3-2*f)
    def h(ix, iy, iz): return _grad[(_perm[(_perm[(ix & 255)] + iy) & 511] + iz) & 511]
    r = 0
    for dx in (0,1):
        for dy in (0,1):
            for dz in (0,1):
                w = (u[:,0] if dx else 1-u[:,0]) * (u[:,1] if dy else 1-u[:,1]) * (u[:,2] if dz else 1-u[:,2])
                r = r + w * h(i[:,0]+dx, i[:,1]+dy, i[:,2]+dz)
    return r*2-1
def fbm3(p, oct=4):
    s = 0; a = 0.5; p = np.asarray(p, np.float64)
    for o in range(oct):
        s = s + a*vnoise3(p); p = p*2.03 + 17.1; a *= 0.5
    return s

def icosphere(sub):
    t = (1+5**0.5)/2
    v = [(-1,t,0),(1,t,0),(-1,-t,0),(1,-t,0),(0,-1,t),(0,1,t),(0,-1,-t),(0,1,-t),(t,0,-1),(t,0,1),(-t,0,-1),(-t,0,1)]
    f = [(0,11,5),(0,5,1),(0,1,7),(0,7,10),(0,10,11),(1,5,9),(5,11,4),(11,10,2),(10,7,6),(7,1,8),(3,9,4),(3,4,2),(3,2,6),(3,6,8),(3,8,9),(4,9,5),(2,4,11),(6,2,10),(8,6,7),(9,8,1)]
    v = [np.array(x, float)/np.linalg.norm(x) for x in v]
    for _ in range(sub):
        cache = {}; nf = []
        def mid(a, b):
            k = (min(a,b), max(a,b))
            if k not in cache:
                m = v[a] + v[b]; v.append(m/np.linalg.norm(m)); cache[k] = len(v)-1
            return cache[k]
        for a,b,c in f:
            ab, bc, ca = mid(a,b), mid(b,c), mid(c,a)
            nf += [(a,ab,ca),(b,bc,ab),(c,ca,bc),(ab,bc,ca)]
        f = nf
    return np.array(v), np.array(f)

def sph_uv(p):
    return np.stack([np.arctan2(p[:,2], p[:,0])/(2*np.pi)+0.5, p[:,1]*0.5+0.5], 1)

# ---- rocks
for k in range(5):
    v, f = icosphere(3)
    off = rng.random(3)*100
    d = 1 + 0.32*fbm3(v*1.3 + off, 4) + 0.12*fbm3(v*4 + off, 2)
    p = v * d[:,None]
    p[:,1] *= [0.55, 0.75, 0.6, 0.9, 0.5][k]
    p[:,0] *= [1.2, 1.0, 1.4, 0.9, 1.6][k]
    low = p[:,1] < -0.25
    p[low,1] = -0.25 + (p[low,1] + 0.25)*0.15
    # chunky planar facets: quantize along a few random planes
    for _ in range(4):
        nrm = rng.normal(size=3); nrm /= np.linalg.norm(nrm)
        dist = p @ nrm; cut = np.quantile(dist, 0.85)
        over = dist > cut
        p[over] -= np.outer(dist[over]-cut, nrm)*0.85
    write_gltf('SM_Rock%d' % k, p, smooth_normals(p, f), sph_uv(v), f)

# ---- terraced mesas / spires (radial grid)
def lathe(name, H, rad_fn, na=56, nh=40, cap=True):
    pts = []; uvs = []
    for j in range(nh+1):
        t = j/nh
        for i in range(na):
            a = 2*np.pi*i/na
            r = rad_fn(a, t)
            pts.append((r*math.cos(a), t*H, r*math.sin(a))); uvs.append((i/na*4, t*H/2))
    pts = np.array(pts); tri = []
    for j in range(nh):
        for i in range(na):
            a = j*na+i; b = j*na+(i+1)%na; c = a+na; d = b+na
            tri += [(a,c,b),(b,c,d)]
    if cap:
        ci = len(pts); top = pts[-na:]
        pts = np.vstack([pts, [[0, H + 0.02*H, 0]]]); uvs.append((0.5, 0.5))
        for i in range(na):
            tri.append((nh*na+i, ci, nh*na+(i+1)%na))
    tri = np.array(tri)
    write_gltf(name, pts, smooth_normals(pts, tri), np.array(uvs), tri)

for k in range(3):
    off = rng.random(3)*50
    def mesa(a, t, off=off, k=k):
        steps = [3, 4, 2][k]
        terr = math.floor(t*steps)/steps
        base = 1.0 - 0.22*terr - (0.06*(t*steps - math.floor(t*steps)))
        n = fbm3(np.array([[math.cos(a)*2+off[0], t*3+off[1], math.sin(a)*2+off[2]]]), 3)[0]
        return max(0.2, base*(1+0.22*n))
    lathe('SM_Mesa%d' % k, [2.2, 3.0, 1.6][k], mesa)
for k in range(2):
    off = rng.random(3)*50
    def spire(a, t, off=off):
        n = fbm3(np.array([[math.cos(a+t*2)*1.5+off[0], t*4+off[1], math.sin(a+t*2)*1.5+off[2]]]), 3)[0]
        return max(0.02, (1-t)**1.3*(1+0.3*n))
    lathe('SM_Spire%d' % k, 5.0, spire, cap=False)

# ---- crystal (hex prism + pointed tip), flat shaded, pivot at base, up=+Y
def crystal():
    na = 6; r = 0.15; h = 1.0; tip = 1.38
    ring0 = [(r*math.cos(2*np.pi*i/na), 0, r*math.sin(2*np.pi*i/na)) for i in range(na)]
    ring1 = [(r*1.05*math.cos(2*np.pi*i/na), h, r*1.05*math.sin(2*np.pi*i/na)) for i in range(na)]
    p = np.array(ring0 + ring1 + [(0, tip, 0), (0, 0, 0)]); tri = []
    for i in range(na):
        j = (i+1)%na
        tri += [(i, na+i, j), (j, na+i, na+j), (na+i, 2*na, na+j), (i, j, 2*na+1)]
    pp, nn, tt = flat(p, np.array(tri))
    write_gltf('SM_Crystal', pp, nn, np.c_[pp[:,0]+pp[:,2], pp[:,1]], tt)
crystal()

# ---- rattler parts
v, f = icosphere(3)
p = v.copy(); p[:,0] *= 1.0; p[:,2] *= 0.75; p[:,1] *= 0.5
ridge = 1 - 0.09*np.abs(np.sin(p[:,0]*np.pi*2.5))
p[:,1] *= ridge; p[:,2] *= ridge
p[p[:,1] < -0.1, 1] = -0.1 + (p[p[:,1] < -0.1, 1] + 0.1)*0.3
write_gltf('SM_Carapace', p, smooth_normals(p, f), sph_uv(v), f)
v, f = icosphere(2)
p = v.copy(); p[:,0] *= 0.8; p[:,1] *= 0.55; p[:,2] *= 0.7
p[:,0] += np.where(p[:,0] > 0, 0.25*np.clip(1-np.abs(p[:,1])*2, 0, 1), 0)  # snout
write_gltf('SM_RattlerHead', p, smooth_normals(p, f), sph_uv(v), f)
def leg():
    na = 8; nh = 6; pts = []; uvs = []
    for j in range(nh+1):
        t = j/nh; r = 0.09*(1-t) + 0.03*t
        for i in range(na):
            a = 2*np.pi*i/na; pts.append((r*math.cos(a), t, r*math.sin(a))); uvs.append((i/na, t))
    pts.append((0, 1.06, 0)); uvs.append((0.5, 1))
    pts = np.array(pts); tri = []
    for j in range(nh):
        for i in range(na):
            a = j*na+i; b = j*na+(i+1)%na; tri += [(a, a+na, b), (b, a+na, b+na)]
    for i in range(na): tri.append((nh*na+i, len(pts)-1, nh*na+(i+1)%na))
    tri = np.array(tri)
    write_gltf('SM_LegSeg', pts, smooth_normals(pts, tri), np.array(uvs), tri)
leg()

# ---- terrain: 300 m square, 2 m grid
N = 151; S = 300.0
xs = np.linspace(-S/2, S/2, N)
X, Z = np.meshgrid(xs, xs)
P2 = np.stack([X.ravel(), Z.ravel(), np.zeros(N*N)], 1)
r = np.sqrt(X**2 + Z**2).ravel()
def sstep(a, b, x): t = np.clip((x-a)/(b-a), 0, 1); return t*t*(3-2*t)
dunes = 4.5*fbm3(P2/45.0 + 3.3, 4) + 1.6*np.sin((X.ravel()*0.8 + Z.ravel()*0.6)/9.0 + 3*fbm3(P2/30.0, 2))
h = dunes * (0.25 + 0.75*sstep(12, 45, r))
rimn = fbm3(np.c_[np.arctan2(Z.ravel(), X.ravel())*4, np.zeros(N*N), r/30], 3)
h += sstep(100, 140, r) * (30 + 18*rimn)
for (cx, cz, cr) in [(60, -40, 14), (-55, 50, 11), (20, 80, 9), (-80, -60, 16)]:
    d = np.sqrt((X.ravel()-cx)**2 + (Z.ravel()-cz)**2)/cr
    h += np.where(d < 1, -4*(1-d**2), 0) + 1.8*np.exp(-((d-1.05)/0.18)**2)
pos = np.stack([X.ravel(), h, Z.ravel()], 1)
tri = []
for j in range(N-1):
    for i in range(N-1):
        a = j*N+i; b = a+1; c = a+N; d = c+1
        tri += [(a, c, b), (b, c, d)]
tri = np.array(tri)
write_gltf('SM_Terrain', pos, smooth_normals(pos, tri), np.stack([X.ravel()/4, Z.ravel()/4], 1), tri)
print('height range', h.min(), h.max(), 'center', h[(N*N)//2])
np.save(os.path.join(ROOT, 'assets', 'terrain_h.npy'), h.reshape(N, N))
