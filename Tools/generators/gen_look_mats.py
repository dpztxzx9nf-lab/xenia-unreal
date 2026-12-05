# v0.13 art pass: rebuilds the world materials in place (same asset paths, so the level keeps its references)
# and adds M_XWater. Dark, muted, real-world look: the Poly Haven CC0 textures in their own colours (desaturated),
# triplanar normals, no orange desert, no glowing cyan sea.
# Run in the editor (no window):
#   UnrealEditor-Cmd.exe Xenia.uproject -ExecutePythonScript="<repo>/Tools/generators/gen_look_mats.py" -unattended -nullrhi -nosplash
# Done token: "XeniaGen LOOK DONE".
import unreal

MAT = '/Game/Xenia/Materials'
TEX = '/Game/Xenia/Textures'
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty


def log(m):
    unreal.log('XeniaGen ' + str(m))


def tex(n, normal=False):
    t = EAL.load_asset(TEX + '/' + n)
    if t is None:
        raise RuntimeError('missing texture ' + n)
    if normal and (t.get_editor_property('compression_settings') != unreal.TextureCompressionSettings.TC_NORMALMAP or t.get_editor_property('srgb')):
        t.set_editor_property('srgb', False)
        t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
        EAL.save_loaded_asset(t)
        log('normal map settings fixed on ' + n)
    return t


def material(name):
    path = MAT + '/' + name
    m = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
    if m is None:
        m = AT.create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())
    else:
        MEL.delete_all_material_expressions(m)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_OPAQUE)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    m.set_editor_property('tangent_space_normal', True)
    return m


Y = [0]


def at():
    Y[0] += 140
    return Y[0]


def texobj(m, t, normal=False):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionTextureObject, -1100, at())
    e.set_editor_property('texture', t)
    if normal:
        e.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    return e


def const(m, v):
    c = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -1100, at())
    c.set_editor_property('r', v)
    return c


def vparam(m, name, col):
    p = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -1100, at())
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', unreal.LinearColor(col[0], col[1], col[2], 1))
    return p


def sparam(m, name, v):
    p = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -1100, at())
    p.set_editor_property('parameter_name', name)
    p.set_editor_property('default_value', v)
    return p


def expr(m, cls):
    return MEL.create_material_expression(m, cls, -1100, at())


def custom(m, code, inputs, out=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    """inputs: list of (name, expression, output_name)"""
    cu = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, at())
    cu.set_editor_property('output_type', out)
    ins = []
    for (n, _, _) in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        ins.append(ci)
    cu.set_editor_property('inputs', ins)
    cu.set_editor_property('code', code)
    for (n, e, o) in inputs:
        MEL.connect_material_expressions(e, o, cu, n)
    return cu


def finish(m, name):
    m.set_editor_property('used_with_instanced_static_meshes', True)   # instanced plants and rocks
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    log('saved ' + name)


# ------------------------------------------------------------------ terrain (and caves)
LAND = r'''
float3 p = WP / 100.0;
float3 n = normalize(N);
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
float macro = smoothstep(0.38, 0.64, Texture2DSample(CrackTex, CrackTexSampler, p.xy / 270.0 + 0.7).r);
float k = smoothstep(0.82, 0.62, n.z);
'''

LAND_COLOR = LAND + r'''
float3 s1 = Texture2DSample(SandTex, SandTexSampler, p.xy / 5.0).rgb;
float3 s2 = Texture2DSample(SandTex, SandTexSampler, p.xy / 31.0 + 0.31).rgb;
float3 cr = Texture2DSample(CrackTex, CrackTexSampler, p.xy / 9.0).rgb;
float big = Texture2DSample(SandTex, SandTexSampler, p.xy / 900.0 + 0.13).r;
float3 rt = Texture2DSample(RockTex, RockTexSampler, p.yz / 7.0).rgb * w.x + Texture2DSample(RockTex, RockTexSampler, p.xz / 7.0).rgb * w.y + Texture2DSample(RockTex, RockTexSampler, p.xy / 7.0).rgb * w.z;
float3 ground = lerp(lerp(s1, s2, 0.4), cr, macro * 0.55);
float3 col = lerp(ground, rt * RockTint.rgb, k);
float l = dot(col, float3(0.3, 0.59, 0.11));
col = lerp(float3(l, l, l), col, Sat) * Tint.rgb * lerp(0.82, 1.12, big);
col *= lerp(float3(1, 1, 1), VC.rgb * 1.5, UseVC);   // v0.13: biome palettes (vertex rgb 0.667 = no change, up to 1.5x brighter for the salt pan)
// v0.14: palettes brighter than neutral (the Salt Flats) turn to a white salt crust instead of bright tan
float wh = saturate(((VC.r + VC.g + VC.b) * 0.5 - 1.1) * 3.0) * UseVC;
col = lerp(col, float3(0.86, 0.87, 0.9) * lerp(0.86, 1.0, big), wh);
float hot = saturate((VC.r - 2.0 * (VC.g + VC.b) - 0.55) * 5.0) * UseVC;   // LAVA: the mesher marks lava rivers strong red
return lerp(col, float3(0.9, 0.22, 0.03), hot);
'''

LAND_NORMAL = LAND + r'''
float2 sn = (Texture2DSample(SandN, SandNSampler, p.xy / 5.0).rg * 2.0 - 1.0) * 0.7;
float2 cn = (Texture2DSample(CrackN, CrackNSampler, p.xy / 9.0).rg * 2.0 - 1.0);
float2 gn = lerp(sn, cn, macro * 0.55);
float3 nG = normalize(float3(n.xy + gn, n.z));
float2 rx = Texture2DSample(RockN, RockNSampler, p.yz / 7.0).rg * 2.0 - 1.0;
float2 ry = Texture2DSample(RockN, RockNSampler, p.xz / 7.0).rg * 2.0 - 1.0;
float2 rz = Texture2DSample(RockN, RockNSampler, p.xy / 7.0).rg * 2.0 - 1.0;
float3 nR = normalize(float3(n.x, n.y + rx.x, n.z + rx.y) * w.x + float3(n.x + ry.x, n.y, n.z + ry.y) * w.y + float3(n.x + rz.x, n.y + rz.y, n.z) * w.z);
return normalize(lerp(nG, nR, k));
'''

LAND_ROUGH = r'''
float3 n = normalize(N);
float k = smoothstep(0.82, 0.62, n.z);
float wet = (1.0 - saturate(VCA)) * UseVC;   // v0.13 new world: alpha = dry (1) to wet (0); rgb is the biome palette
return lerp(lerp(0.93, 0.86, k), 0.4, wet);
'''


def land(name, cave):
    m = material(name)
    m.set_editor_property('tangent_space_normal', False)   # the custom node returns a world-space normal
    sand, crack, rock = tex('T_aerial_sand_diff'), tex('T_cracked_red_ground_diff'), tex('T_cliff_side_diff')
    sandn, crackn, rockn = tex('T_aerial_sand_nor_dx', True), tex('T_cracked_red_ground_nor_dx', True), tex('T_cliff_side_nor_dx', True)
    wp = expr(m, unreal.MaterialExpressionWorldPosition)
    nn = expr(m, unreal.MaterialExpressionVertexNormalWS)
    vc = expr(m, unreal.MaterialExpressionVertexColor)
    tint = vparam(m, 'Tint', (0.66, 0.62, 0.57) if not cave else (0.5, 0.49, 0.5))
    rtint = vparam(m, 'RockTint', (0.85, 0.82, 0.8))
    sat = sparam(m, 'Sat', 0.5)
    usevc = sparam(m, 'UseVC', 0.0)
    T_sand, T_crack, T_rock = texobj(m, sand), texobj(m, crack), texobj(m, rock)
    col = custom(m, LAND_COLOR, [('SandTex', T_sand, ''), ('CrackTex', T_crack, ''), ('RockTex', T_rock, ''), ('WP', wp, ''), ('N', nn, ''),
                                 ('Tint', tint, ''), ('RockTint', rtint, ''), ('Sat', sat, ''), ('VC', vc, ''), ('UseVC', usevc, '')])
    nrm = custom(m, LAND_NORMAL, [('SandN', texobj(m, sandn, True), ''), ('CrackN', texobj(m, crackn, True), ''), ('RockN', texobj(m, rockn, True), ''),
                                  ('CrackTex', T_crack, ''), ('WP', wp, ''), ('N', nn, '')])
    rough = custom(m, LAND_ROUGH, [('N', nn, ''), ('VCA', vc, 'A'), ('UseVC', usevc, '')], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    MEL.connect_material_property(col, '', MP.MP_BASE_COLOR)
    MEL.connect_material_property(nrm, '', MP.MP_NORMAL)
    MEL.connect_material_property(rough, '', MP.MP_ROUGHNESS)
    if not cave:
        # the Cinder Wastes' lava rivers glow (same marker as the base colour)
        lava = custom(m, r'''float hot = saturate((VC.r - 2.0 * (VC.g + VC.b) - 0.55) * 5.0) * UseVC;
float f = 0.75 + 0.25 * sin(T * 1.7 + WP.x * 0.004 + WP.y * 0.003);
return hot * float3(2.4, 0.5, 0.05) * f;''',
                      [('VC', vc, ''), ('WP', wp, ''), ('T', expr(m, unreal.MaterialExpressionTime), ''), ('UseVC', usevc, '')])
        MEL.connect_material_property(lava, '', MP.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(const(m, 0.3), '', MP.MP_SPECULAR)
    if cave:
        # caves: no sky. Material AO only darkens sky/ambient light, so crystals and lamps still light the walls
        ao = custom(m, r'return lerp(1.0, 0.03, smoothstep(150.0, 900.0, -WP.z));', [('WP', wp, '')], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        MEL.connect_material_property(ao, '', MP.MP_AMBIENT_OCCLUSION)
    finish(m, name)


land('M_XTerrain', False)
land('M_XCave', True)

# ------------------------------------------------------------------ rock (mesas, spires, boulders): tinted triplanar stone
ROCK_COLOR = r'''
float3 p = WP / 100.0; float3 n = normalize(N);
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
float3 t = Texture2DSample(RockTex, RockTexSampler, p.yz / 4.0).rgb * w.x + Texture2DSample(RockTex, RockTexSampler, p.xz / 4.0).rgb * w.y + Texture2DSample(RockTex, RockTexSampler, p.xy / 4.0).rgb * w.z;
float l = dot(t, float3(0.3, 0.59, 0.11));
float3 c = lerp(C1.rgb, C2.rgb, saturate((l - 0.2) * 1.8));
c *= lerp(0.9, 1.06, 0.5 + 0.5 * sin(p.z * 1.3 + l * 2.0));   // faint strata
c = lerp(c, c * 1.12, saturate(n.z) * 0.6);                     // dusty tops
return c;
'''
ROCK_NORMAL = r'''
float3 p = WP / 100.0; float3 n = normalize(N);
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
float2 rx = Texture2DSample(RockN, RockNSampler, p.yz / 4.0).rg * 2.0 - 1.0;
float2 ry = Texture2DSample(RockN, RockNSampler, p.xz / 4.0).rg * 2.0 - 1.0;
float2 rz = Texture2DSample(RockN, RockNSampler, p.xy / 4.0).rg * 2.0 - 1.0;
return normalize(float3(n.x, n.y + rx.x, n.z + rx.y) * w.x + float3(n.x + ry.x, n.y, n.z + ry.y) * w.y + float3(n.x + rz.x, n.y + rz.y, n.z) * w.z);
'''
m = material('M_XRock')
m.set_editor_property('tangent_space_normal', False)
wp = expr(m, unreal.MaterialExpressionWorldPosition); nn = expr(m, unreal.MaterialExpressionVertexNormalWS)
c = custom(m, ROCK_COLOR, [('RockTex', texobj(m, tex('T_cliff_side_diff')), ''), ('WP', wp, ''), ('N', nn, ''),
                           ('C1', vparam(m, 'Color', (0.1, 0.095, 0.09)), ''), ('C2', vparam(m, 'Color2', (0.38, 0.35, 0.32)), '')])
nr = custom(m, ROCK_NORMAL, [('RockN', texobj(m, tex('T_cliff_side_nor_dx', True), True), ''), ('WP', wp, ''), ('N', nn, '')])
MEL.connect_material_property(c, '', MP.MP_BASE_COLOR)
MEL.connect_material_property(nr, '', MP.MP_NORMAL)
MEL.connect_material_property(const(m, 0.9), '', MP.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.25), '', MP.MP_SPECULAR)
finish(m, 'M_XRock')

# ------------------------------------------------------------------ props and buildings: the colour plus a light worn grime
PROP = r'''
float3 p = WP / 100.0; float3 n = normalize(N);
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
float3 t = Texture2DSample(G, GSampler, p.yz / 1.6).rgb * w.x + Texture2DSample(G, GSampler, p.xz / 1.6).rgb * w.y + Texture2DSample(G, GSampler, p.xy / 1.6).rgb * w.z;
float l = dot(t, float3(0.3, 0.59, 0.11));
return C.rgb * lerp(0.8, 1.06, saturate(l * 1.6)) * Wear + C.rgb * (1.0 - Wear);
'''
m = material('M_XColor')
wp = expr(m, unreal.MaterialExpressionWorldPosition); nn = expr(m, unreal.MaterialExpressionVertexNormalWS)
c = custom(m, PROP, [('G', texobj(m, tex('T_cliff_side_diff')), ''), ('WP', wp, ''), ('N', nn, ''),
                     ('C', vparam(m, 'Color', (0.5, 0.5, 0.5)), ''), ('Wear', sparam(m, 'Wear', 1.0), '')])
MEL.connect_material_property(c, '', MP.MP_BASE_COLOR)
MEL.connect_material_property(sparam(m, 'Roughness', 0.72), '', MP.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.3), '', MP.MP_SPECULAR)
MEL.connect_material_property(sparam(m, 'Metallic', 0.0), '', MP.MP_METALLIC)
finish(m, 'M_XColor')

# ------------------------------------------------------------------ water: dark, glossy, moving ripples, sky at grazing angles
WATER_N = r'''
float2 p = WP.xy / 100.0;
float2 a = Texture2DSample(NT, NTSampler, p / 9.0 + T * float2(0.021, 0.013)).rg * 2.0 - 1.0;
float2 b = Texture2DSample(NT, NTSampler, p / 23.0 - T * float2(0.011, 0.017)).rg * 2.0 - 1.0;
float2 c = Texture2DSample(NT, NTSampler, p / 61.0 + T * float2(0.004, -0.006)).rg * 2.0 - 1.0;
return normalize(float3((a * 0.35 + b * 0.3 + c * 0.25) * Chop, 1.0));
'''
WATER_C = r'''
float f = pow(1.0 - saturate(abs(dot(normalize(CV), float3(0, 0, 1)))), 4.0);
return lerp(Deep.rgb, Sky.rgb, f * 0.8);
'''
m = material('M_XWater')
m.set_editor_property('tangent_space_normal', False)
wp = expr(m, unreal.MaterialExpressionWorldPosition)
tm = expr(m, unreal.MaterialExpressionTime)
cv = expr(m, unreal.MaterialExpressionCameraVectorWS)
nr = custom(m, WATER_N, [('NT', texobj(m, tex('T_aerial_sand_nor_dx', True), True), ''), ('WP', wp, ''), ('T', tm, ''), ('Chop', sparam(m, 'Chop', 0.6), '')])
cc = custom(m, WATER_C, [('CV', cv, ''), ('Deep', vparam(m, 'Deep', (0.012, 0.026, 0.03)), ''), ('Sky', vparam(m, 'Sky', (0.08, 0.095, 0.105)), '')])
MEL.connect_material_property(cc, '', MP.MP_BASE_COLOR)
MEL.connect_material_property(nr, '', MP.MP_NORMAL)
MEL.connect_material_property(sparam(m, 'Roughness', 0.07), '', MP.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.6), '', MP.MP_SPECULAR)
finish(m, 'M_XWater')


# ------------------------------------------------------------------ level instances: muted colours
def mi(name, params):
    inst = EAL.load_asset(MAT + '/' + name)
    if inst is None:
        log('skip missing ' + name)
        return
    for k, v in params.items():
        MEL.set_material_instance_vector_parameter_value(inst, k, unreal.LinearColor(v[0], v[1], v[2], 1))
    EAL.save_loaded_asset(inst)
    log('muted ' + name)


mi('MI_Mesa', {'Color': (0.11, 0.095, 0.085), 'Color2': (0.42, 0.37, 0.32)})
mi('MI_Rock', {'Color': (0.085, 0.08, 0.075), 'Color2': (0.35, 0.33, 0.3)})
mi('MI_Spire', {'Color': (0.07, 0.066, 0.064), 'Color2': (0.3, 0.285, 0.27)})
mi('MI_Plant', {'Color': (0.11, 0.13, 0.09)})
mi('MI_Bulb', {'Color': (0.22, 0.45, 0.32)})
mi('MI_Planet', {'Color': (0.3, 0.29, 0.32)})
mi('MI_Moon', {'Color': (0.5, 0.49, 0.47)})
log('LOOK DONE')
