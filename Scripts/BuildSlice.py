import math, random, os, json, unreal

def log(m): unreal.log("XSLICE " + str(m))
random.seed(7)
V = unreal.Vector; R = unreal.Rotator
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
MATDIR = '/Game/Xenia/Materials'
SRC = os.environ.get('XENIA_SLICE_ASSETS', os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'slice-assets')).replace('\\', '/'))

def fresh(path):
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)

# ---------------- imports (procedural glTF meshes, Poly Haven CC0 textures, Kenney CC0 sounds)
def import_dir(sub, dest, exts):
    tasks = []
    for f in sorted(os.listdir(os.path.join(SRC, sub))):
        if not f.lower().endswith(exts): continue
        name = os.path.splitext(f)[0]
        if EAL.does_asset_exist(dest + '/' + name): continue
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(SRC, sub, f))
        t.set_editor_property('destination_path', dest)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        tasks.append(t)
    if tasks:
        AT.import_asset_tasks(tasks)
        for t in tasks: log("imported %s -> %s" % (os.path.basename(t.get_editor_property('filename')), list(t.get_editor_property('imported_object_paths'))[:3]))

import_dir('tex', '/Game/Xenia/Textures', ('.jpg', '.png'))
import_dir('wav', '/Game/Xenia/Audio', ('.wav',))
import_dir('mesh', '/Game/Xenia/Meshes', ('.gltf',))

def find_mesh(name):
    for p in EAL.list_assets('/Game/Xenia/Meshes', recursive=True, include_folder=False):
        a = p.split('.')[0]
        if a.split('/')[-1] == name:
            o = EAL.load_asset(a)
            if isinstance(o, unreal.StaticMesh): return o
    return None

meshes = {}
for n in ['SM_Terrain', 'SM_Cave0', 'SM_Cave1', 'SM_Cave2', 'SM_Crystal', 'SM_Carapace', 'SM_RattlerHead', 'SM_LegSeg'] + ['SM_Rock%d' % i for i in range(5)] + ['SM_Mesa%d' % i for i in range(3)] + ['SM_Spire%d' % i for i in range(2)]:
    m = find_mesh(n)
    meshes[n] = m
    if m:
        bs = m.get_editor_property('body_setup')
        if bs:
            bs.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        EAL.save_loaded_asset(m)
        b = m.get_bounds()
        log("mesh %s extent=%s origin=%s" % (n, b.box_extent, b.origin))
    else:
        log("MISSING mesh %s" % n)
ext = meshes['SM_Terrain'].get_bounds().box_extent
UNIT = 15000.0 / max(ext.x, ext.y)   # scale so 1 authored meter = 100 uu
log("unit scale %.4f (terrain extent %s)" % (UNIT, ext))

def tex(n): return EAL.load_asset('/Game/Xenia/Textures/' + n)
def snd(n): return EAL.load_asset('/Game/Xenia/Audio/' + n)
beam = snd('S_Beam')
if beam:
    beam.set_editor_property('looping', True); EAL.save_loaded_asset(beam)

def new_material(name):
    fresh(MATDIR + '/' + name)
    return AT.create_asset(name, MATDIR, unreal.Material, unreal.MaterialFactoryNew())

def const(m, v, x, y):
    c = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, x, y); c.set_editor_property('r', v); return c

def vparam(m, name, col, x, y):
    p = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property('parameter_name', name); p.set_editor_property('default_value', unreal.LinearColor(*col, 1)); return p

def custom(m, code, inputs, x=-300, y=0, out=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    cu = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
    cu.set_editor_property('output_type', out)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput(); ci.set_editor_property('input_name', n); ins.append(ci)
    cu.set_editor_property('inputs', ins)
    cu.set_editor_property('code', code)
    return cu

# --- lit flat-color material
m = new_material('M_XColor')
MEL.connect_material_property(vparam(m, 'Color', (0.5, 0.5, 0.5), -400, 0), '', unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(const(m, 0.75, -400, 200), '', unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.25, -400, 300), '', unreal.MaterialProperty.MP_SPECULAR)
m.set_editor_property('used_with_skeletal_mesh', True)
MEL.recompile_material(m); color_mat = m

# --- unlit glow
g = new_material('M_XGlow')
g.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
MEL.connect_material_property(vparam(g, 'Color', (0.2, 1, 1), -400, 0), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(g); glow_mat = g

def texobj(m, t, x, y):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionTextureObject, x, y); e.set_editor_property('texture', t); return e

TRI = r'''
float3 tri(Texture2D T, SamplerState S, float3 p, float3 w, float sc) {
  return Texture2DSample(T, S, p.yz/sc).rgb*w.x + Texture2DSample(T, S, p.xz/sc).rgb*w.y + Texture2DSample(T, S, p.xy/sc).rgb*w.z;
}'''
# --- triplanar stylized rock (tint between Color and Color2 by texture luminance, strata bands)
rk = new_material('M_XRock')
cu = custom(rk, r'''
float3 p = WP / 100.0;
float3 n = normalize(N);
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
float3 t = Texture2DSample(RockTex, RockTexSampler, p.yz/4.0).rgb*w.x + Texture2DSample(RockTex, RockTexSampler, p.xz/4.0).rgb*w.y + Texture2DSample(RockTex, RockTexSampler, p.xy/4.0).rgb*w.z;
float l = dot(t, float3(0.3, 0.59, 0.11));
float3 c = lerp(C1, C2, saturate((l - 0.25) * 2.2));
float strata = 0.5 + 0.5 * sin(p.z * 1.7 + l * 3.0);
c *= lerp(0.82, 1.12, strata);
c = lerp(c, c * float3(1.15, 1.05, 0.9), saturate(n.z));  // sun-baked tops
return c;
''', ['RockTex', 'WP', 'N', 'C1', 'C2'])
MEL.connect_material_expressions(texobj(rk, tex('T_cliff_side_diff'), -700, -200), '', cu, 'RockTex')
MEL.connect_material_expressions(MEL.create_material_expression(rk, unreal.MaterialExpressionWorldPosition, -700, 0), '', cu, 'WP')
MEL.connect_material_expressions(MEL.create_material_expression(rk, unreal.MaterialExpressionVertexNormalWS, -700, 100), '', cu, 'N')
MEL.connect_material_expressions(vparam(rk, 'Color', (0.16, 0.08, 0.17), -700, 200), '', cu, 'C1')
MEL.connect_material_expressions(vparam(rk, 'Color2', (0.48, 0.28, 0.42), -700, 300), '', cu, 'C2')
MEL.connect_material_property(cu, '', unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(const(rk, 0.92, -300, 200), '', unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(rk, 0.2, -300, 300), '', unreal.MaterialProperty.MP_SPECULAR)
MEL.recompile_material(rk); rock_mat = rk

# --- terrain: stylized sand + cracked flats, triplanar cliff rock on slopes
def ground_mat(name, cave=False):
    tm = new_material(name)
    cu = custom(tm, (r'''
    float3 p = WP / 100.0;
    float3 n = normalize(N);
    float s  = dot(Texture2DSample(SandTex, SandTexSampler, p.xy/7.0).rgb, float3(0.3,0.59,0.11));
    float s2 = dot(Texture2DSample(SandTex, SandTexSampler, p.xy/41.0 + 0.31).rgb, float3(0.3,0.59,0.11));
    float c  = dot(Texture2DSample(CrackTex, CrackTexSampler, p.xy/8.0).rgb, float3(0.3,0.59,0.11));
    float macro = smoothstep(0.42, 0.58, Texture2DSample(CrackTex, CrackTexSampler, p.xy/230.0 + 0.7).r);
    float3 sandCol  = lerp(float3(0.62, 0.30, 0.15), float3(0.86, 0.52, 0.28), saturate((s - 0.3) * 1.8 + (s2 - 0.45)));
    float3 crackCol = lerp(float3(0.30, 0.12, 0.10), float3(0.62, 0.30, 0.20), saturate((c - 0.2) * 1.7));
    float3 ground = lerp(sandCol, crackCol, macro * 0.85);
    float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
    float3 rt = Texture2DSample(RockTex, RockTexSampler, p.yz/6.0).rgb*w.x + Texture2DSample(RockTex, RockTexSampler, p.xz/6.0).rgb*w.y + Texture2DSample(RockTex, RockTexSampler, p.xy/6.0).rgb*w.z;
    float rl = dot(rt, float3(0.3,0.59,0.11));
    float3 rockCol = lerp(float3(0.20, 0.08, 0.09), float3(0.58, 0.30, 0.26), saturate((rl - 0.25) * 2.0)) * lerp(0.93, 1.04, 0.5 + 0.5*sin(p.z*0.55 + s2*3.0));
    float k = smoothstep(0.78, 0.6, n.z);
    return lerp(ground, rockCol, k) * TINT;
    ''').replace('TINT', 'float3(0.8, 0.78, 0.9)' if cave else '1.0'), ['SandTex', 'CrackTex', 'RockTex', 'WP', 'N'])
    MEL.connect_material_expressions(texobj(tm, tex('T_aerial_sand_diff'), -700, -300), '', cu, 'SandTex')
    MEL.connect_material_expressions(texobj(tm, tex('T_cracked_red_ground_diff'), -700, -150), '', cu, 'CrackTex')
    MEL.connect_material_expressions(texobj(tm, tex('T_cliff_side_diff'), -700, 0), '', cu, 'RockTex')
    MEL.connect_material_expressions(MEL.create_material_expression(tm, unreal.MaterialExpressionWorldPosition, -700, 150), '', cu, 'WP')
    MEL.connect_material_expressions(MEL.create_material_expression(tm, unreal.MaterialExpressionVertexNormalWS, -700, 250), '', cu, 'N')
    MEL.connect_material_property(cu, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(const(tm, 0.95, -300, 200), '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(const(tm, 0.15, -300, 300), '', unreal.MaterialProperty.MP_SPECULAR)

    if cave:
        # caves: no sky. Material AO only darkens sky/ambient light, so crystals and lamps still light the walls
        ao = custom(tm, r'return lerp(1.0, 0.03, smoothstep(150.0, 900.0, -WP.z));', ['WP'], -300, 420, unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        MEL.connect_material_expressions(MEL.create_material_expression(tm, unreal.MaterialExpressionWorldPosition, -700, 420), '', ao, 'WP')
        MEL.connect_material_property(ao, '', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.recompile_material(tm)
    return tm
terrain_mat = ground_mat('M_XTerrain')
cave_mat = ground_mat('M_XCave', True)


# --- ink outline post-process: resolution-scaled, depth (inverse-depth laplacian) + normal edges
o = new_material('M_XOutline')
o.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
o.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
st = MEL.create_material_expression(o, unreal.MaterialExpressionSceneTexture, -700, 0)
st.set_editor_property('scene_texture_id', unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
cu = custom(o, r'''
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float px = max(1.0, View.ViewSizeAndInvSize.y / 1080.0) * 1.15;
float2 t = View.BufferSizeAndInvSize.zw * px;
float d  = SceneTextureLookup(uv, 1, false).r;
float2 o4[4] = { float2(t.x, 0), float2(-t.x, 0), float2(0, t.y), float2(0, -t.y) };
float inv = 0; float ndot = 1.0;
float3 n = SceneTextureLookup(uv, 8, false).rgb;
float dmin = d;
for (int i = 0; i < 4; i++) {
  float di = SceneTextureLookup(uv + o4[i], 1, false).r;
  inv += 1.0 / di; dmin = min(dmin, di);
  float3 ni = SceneTextureLookup(uv + o4[i], 8, false).rgb;
  ndot = min(ndot, dot(n, ni));
}
float lap = abs(inv - 4.0 / d) * d;
float de = smoothstep(0.035, 0.09, lap);
float near = 1.0 - smoothstep(4000.0, 14000.0, dmin);
float ne = smoothstep(0.18, 0.4, 1.0 - ndot) * near;
float fade = 1.0 - smoothstep(25000.0, 120000.0, dmin);
float e = saturate(max(de, ne)) * fade;
return lerp(Scene, Scene * float3(0.05, 0.03, 0.08), e * 0.92);
''', ['Scene'])
MEL.connect_material_expressions(st, 'Color', cu, 'Scene')
MEL.connect_material_property(cu, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(o); outline_mat = o

def mi(name, parent, params):
    path = MATDIR + '/' + name
    fresh(path)
    inst = AT.create_asset(name, MATDIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(inst, parent)
    for k, v in params.items():
        MEL.set_material_instance_vector_parameter_value(inst, k, unreal.LinearColor(*v, 1))
    EAL.save_loaded_asset(inst)
    return inst

mat_mesa  = mi('MI_Mesa',  rock_mat, {'Color': (0.20, 0.07, 0.07), 'Color2': (0.72, 0.36, 0.26)})
mat_rock  = mi('MI_Rock',  rock_mat, {'Color': (0.10, 0.07, 0.14), 'Color2': (0.40, 0.28, 0.44)})
mat_spire = mi('MI_Spire', rock_mat, {'Color': (0.08, 0.05, 0.12), 'Color2': (0.30, 0.20, 0.42)})
mat_plant = mi('MI_Plant', color_mat, {'Color': (0.02, 0.32, 0.30)})
mat_bulb  = mi('MI_Bulb',  glow_mat, {'Color': (0.15, 1.2, 0.9)})
mat_planet = mi('MI_Planet', color_mat, {'Color': (0.42, 0.30, 0.62)})
mat_moon  = mi('MI_Moon', color_mat, {'Color': (0.75, 0.62, 0.55)})
for a in (color_mat, glow_mat, outline_mat, rock_mat, terrain_mat, cave_mat):
    EAL.save_loaded_asset(a)

# ---------------- level
unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
fresh('/Game/XeniaSlice')
if not les.new_level('/Game/XeniaSlice'):
    raise RuntimeError('new_level failed')
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
SPH = EAL.load_asset('/Engine/BasicShapes/Sphere'); CYL = EAL.load_asset('/Engine/BasicShapes/Cylinder')
CONE = EAL.load_asset('/Engine/BasicShapes/Cone'); CUBE = EAL.load_asset('/Engine/BasicShapes/Cube')

def spawn(cls, loc=V(0,0,0), rot=R(0,0,0)): return eas.spawn_actor_from_class(cls, loc, rot)
def smesh(mesh, loc, scale, mat=None, rot=R(0,0,0), label=None, shadow=True):
    a = spawn(unreal.StaticMeshActor, loc, rot)
    c = a.static_mesh_component
    c.set_static_mesh(mesh)
    if mat: c.set_material(0, mat)
    c.set_cast_shadow(shadow)
    a.set_actor_scale3d(scale)
    if label: a.set_actor_label(label)
    return a

terrain = smesh(meshes['SM_Terrain'], V(0,0,0), V(UNIT,UNIT,UNIT), terrain_mat, label='Terrain')
# caves: same transform as the terrain (generated in the same frame), tagged so the game can tell it is underground
CAVES = json.load(open(os.path.join(SRC, 'caves.json')))
for k in range(3):
    if meshes.get('SM_Cave%d' % k):
        cv = smesh(meshes['SM_Cave%d' % k], V(0,0,0), V(UNIT,UNIT,UNIT), cave_mat, label='Cave%d' % k)
        cv.set_editor_property('tags', ['XeniaCave'])
        log("cave %d placed bounds=%s" % (k, cv.get_actor_bounds(False)))

def ground(x, y):
    try:
        hit = unreal.SystemLibrary.line_trace_single(world, V(x,y,20000), V(x,y,-20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        if isinstance(hit, tuple): hit = hit[-1] if not isinstance(hit[0], bool) or hit[0] else None
        if hit:
            t = hit.to_tuple()
            if t[0]: return t[5].z
    except Exception as e:
        log("trace err %s" % e)
    return None
gz = ground(0, 0); log("ground at spawn z=%s" % gz)
if gz is None: gz = 60.0
def gnd(x, y):
    z = ground(x, y)
    return gz if z is None else z

ORE = [(1400,500),(1800,-900),(600,-1600),(-900,1500),(-1700,-600),(3800,2600),(-3500,3200),(4200,-3600),(-4400,-3000),(600,5200),(7000,400),(-6800,800)]
def clear(x, y, r):
    if math.hypot(x, y) < 700 + r: return False
    for c in CAVES:   # keep cave mouths and the trench in front of them open
        mx, my = c['mouth'][0], c['mouth'][1]
        if math.hypot(x - mx, y - my) < 1800 + r: return False
    return all(math.hypot(x-a, y-b) > 450 + r for a, b in ORE)

def polar(rmin, rmax):
    a = random.uniform(0, 2*math.pi); r = random.uniform(rmin, rmax)
    return r*math.cos(a), r*math.sin(a)

placed = 0
for i in range(9):   # big terraced mesas as landmarks
    for _ in range(20):
        x, y = polar(4500, 9500); s = random.uniform(7, 14)
        if clear(x, y, s*100): break
    smesh(meshes['SM_Mesa%d' % (i % 3)], V(x, y, gnd(x, y) - 250), V(s*UNIT, s*UNIT*random.uniform(0.8,1.2), s*UNIT*random.uniform(0.8,1.1)), mat_mesa, R(0, random.uniform(0,360), 0), 'Mesa%d' % i)
for i in range(10):
    for _ in range(20):
        x, y = polar(3000, 10500); s = random.uniform(1.6, 3.4)
        if clear(x, y, s*100): break
    smesh(meshes['SM_Spire%d' % (i % 2)], V(x, y, gnd(x, y) - 50), V(s*UNIT, s*UNIT, s*UNIT*random.uniform(0.9,1.5)), mat_spire, R(random.uniform(-5,5), random.uniform(0,360), random.uniform(-5,5)), 'Spire%d' % i)
for i in range(110):
    for _ in range(20):
        x, y = polar(900, 12000); s = random.choice([0.5, 0.7, 0.9, 1.2, 1.6, 2.2, 3.0, 4.5])
        if clear(x, y, s*120): break
    smesh(meshes['SM_Rock%d' % random.randrange(5)], V(x, y, gnd(x, y) - s*20), V(s*UNIT, s*UNIT*random.uniform(0.8,1.2), s*UNIT*random.uniform(0.8,1.2)), mat_rock, R(random.uniform(-10,10), random.uniform(0,360), random.uniform(-10,10)), 'Rock%d' % i)
for i in range(60):  # alien bulb plants with glowing tips
    x, y = polar(600, 10000)
    if not clear(x, y, 50): continue
    z = gnd(x, y); h = random.uniform(1.0, 3.2)
    a = smesh(CYL, V(x, y, z + h*50), V(0.09, 0.09, h), mat_plant, R(random.uniform(-12,12), 0, random.uniform(-12,12)), 'Stalk%d' % i)
    a.static_mesh_component.set_collision_profile_name('NoCollision')
    b = smesh(SPH, V(x, y, z + h*100 + 20), V(0.5, 0.5, 0.42), mat_bulb if random.random() < 0.55 else mat_plant, R(0,0,0), 'Bulb%d' % i)
    b.static_mesh_component.set_collision_profile_name('NoCollision')

# sky bodies: a ringed gas giant and a small moon
pl = smesh(SPH, V(520000, 300000, 210000), V(2600, 2600, 2600), mat_planet, R(0,0,0), 'Planet', shadow=False)
pl.static_mesh_component.set_collision_profile_name('NoCollision')
ring = smesh(CYL, V(520000, 300000, 210000), V(5200, 5200, 6), mat_moon, R(14, 30, -18), 'PlanetRing', shadow=False)
ring.static_mesh_component.set_collision_profile_name('NoCollision')
mn = smesh(SPH, V(380000, -260000, 300000), V(600, 600, 600), mat_moon, R(0,0,0), 'Moon', shadow=False)
mn.static_mesh_component.set_collision_profile_name('NoCollision')

for (x, y, sx, sy) in [(14500,0,2,300),(-14500,0,2,300),(0,14500,300,2),(0,-14500,300,2)]:
    w = smesh(CUBE, V(x, y, 4000), V(sx, sy, 80), None, R(0,0,0), 'Wall')
    w.set_actor_hidden_in_game(True)

# lighting
sun = spawn(unreal.DirectionalLight, V(0,0,1000), R(0,-34,38)); sun.set_actor_label('Sun')
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sc.set_editor_property('intensity', 8.0)
sc.set_editor_property('light_color', unreal.Color(255, 226, 196, 255))
sc.set_editor_property('atmosphere_sun_light', True)
sc.set_editor_property('dynamic_shadow_cascades', 3)
sc.set_editor_property('dynamic_shadow_distance_movable_light', 14000.0)
sc.set_editor_property('cascade_distribution_exponent', 2.6)
sky_atmo = spawn(unreal.SkyAtmosphere, V(0,0,0))
sac = sky_atmo.get_component_by_class(unreal.SkyAtmosphereComponent)
sac.set_editor_property('sky_luminance_factor', unreal.LinearColor(1.0, 0.85, 1.15, 1))
sac.set_editor_property('mie_scattering_scale', 0.008)
sky = spawn(unreal.SkyLight, V(0,0,500))
skc = sky.get_component_by_class(unreal.SkyLightComponent)
skc.set_mobility(unreal.ComponentMobility.MOVABLE)
skc.set_editor_property('real_time_capture', False)
skc.set_editor_property('intensity', 0.9)
skc.set_editor_property('light_color', unreal.Color(220, 210, 255, 255))
fog = spawn(unreal.ExponentialHeightFog, V(0,0,0))
fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
fc.set_editor_property('fog_density', 0.009)
fc.set_editor_property('fog_height_falloff', 0.22)
fc.set_editor_property('fog_inscattering_luminance', unreal.LinearColor(0.26, 0.18, 0.34, 1))
fc.set_editor_property('directional_inscattering_luminance', unreal.LinearColor(0.55, 0.35, 0.2, 1))
fc.set_editor_property('directional_inscattering_exponent', 8.0)
fc.set_editor_property('start_distance', 1500.0)

# post-process: ink outlines + grade
ppv = spawn(unreal.PostProcessVolume, V(0,0,0))
ppv.set_editor_property('unbound', True)
s = ppv.get_editor_property('settings')
def setpp(k, v):
    s.set_editor_property('override_' + k, True); s.set_editor_property(k, v)
setpp('auto_exposure_method', unreal.AutoExposureMethod.AEM_MANUAL)
setpp('auto_exposure_bias', -0.2)
setpp('auto_exposure_apply_physical_camera_exposure', False)
setpp('color_saturation', unreal.Vector4(1.15, 1.12, 1.2, 1))
setpp('color_contrast', unreal.Vector4(1.12, 1.12, 1.12, 1))
setpp('color_gain_shadows', unreal.Vector4(0.92, 0.9, 1.1, 1))
setpp('color_saturation_shadows', unreal.Vector4(1.2, 1.2, 1.2, 1))
setpp('color_gain_highlights', unreal.Vector4(1.04, 1.0, 0.94, 1))
setpp('vignette_intensity', 0.35)
setpp('bloom_intensity', 0.6)
setpp('bloom_threshold', 1.0)
wb = unreal.WeightedBlendables()
wb.set_editor_property('array', [unreal.WeightedBlendable(1.0, outline_mat)])
s.set_editor_property('weighted_blendables', wb)
ppv.set_editor_property('settings', s)

nav = spawn(unreal.NavMeshBoundsVolume, V(0, 0, 0))
nav.set_actor_scale3d(V(140, 140, 50))
log("navbounds %s" % (nav.get_actor_bounds(False),))

spawn(unreal.PlayerStart, V(0, 0, gz + 120))

hub = spawn(unreal.XeniaAssetHub, V(0,0,0)); hub.set_actor_label('XeniaAssetHub')
hp = hub.set_editor_property
hp('char_mesh', EAL.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple'))
hp('char_mesh_alt', EAL.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple'))
hp('char_anim', EAL.load_asset('/Game/Variant_Shooter/Anims/ABP_TP_Rifle').generated_class())
hp('relaxed_idle', EAL.load_asset('/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle'))
hp('gun_mesh', EAL.load_asset('/Game/Weapons/Rifle/Meshes/SM_Rifle'))
hp('sphere', SPH); hp('cylinder', CYL); hp('cone', CONE); hp('cube', CUBE)
hp('color_mat', color_mat); hp('glow_mat', glow_mat); hp('rock_mat', rock_mat)
hp('rocks', [meshes['SM_Rock%d' % i] for i in range(5)])
hp('crystal', meshes['SM_Crystal']); hp('carapace', meshes['SM_Carapace']); hp('rattler_head', meshes['SM_RattlerHead']); hp('leg_seg', meshes['SM_LegSeg'])
hp('shot_sounds', [snd('S_Shot1'), snd('S_Shot2')]); hp('beam_loop', beam)
hp('ore_hit_sounds', [snd('S_OreHit1'), snd('S_OreHit2')]); hp('ore_crack', snd('S_OreCrack'))
hp('bite', snd('S_Bite')); hp('rattler_hurt', snd('S_RattlerHurt')); hp('rattler_death', snd('S_RattlerDeath'))
hp('steps', [snd('S_Step1'), snd('S_Step2'), snd('S_Step3')]); hp('player_hurt', snd('S_PlayerHurt')); hp('land', snd('S_Land'))
hp('hit_confirm', snd('S_Hit')); hp('crit_confirm', snd('S_Crit')); hp('kill_confirm', snd('S_Kill'))

les.save_current_level()
EAL.save_directory('/Game/Xenia', only_if_is_dirty=False, recursive=True)
log("DONE actors=%d" % len(eas.get_all_level_actors()))
