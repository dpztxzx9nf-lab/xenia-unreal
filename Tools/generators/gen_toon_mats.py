# v0.14 look: simple, flat-shaded, bold colours (the pre-v0.13 look Brock liked) plus Borderlands-style thick
# black ink outlines, a saturated warm desert, cyan crystals and a bright teal sea. Rebuilds the world materials in
# place (same asset paths) and adds the M_XInk post-process. Replaces gen_look_mats.py (the v0.13 muted pass).
# Run in the editor (no window):
#   UnrealEditor-Cmd.exe Xenia.uproject -ExecutePythonScript="<repo>/Tools/generators/gen_toon_mats.py" -unattended -nullrhi -nosplash
# Done token: "XeniaGen TOON DONE".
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


def clear(m):
    """delete_all_material_expressions leaves part of the old graph in UE 5.8 (old parameter defaults won):
    also remove every expression object whose outer is this material."""
    MEL.delete_all_material_expressions(m)
    left = [e for e in unreal.ObjectIterator(unreal.MaterialExpression) if e.get_outer() == m]
    for e in left:
        MEL.delete_material_expression(m, e)
    log('cleared %s found=%d num=%d' % (m.get_name(), len(left), MEL.get_num_material_expressions(m)))


def material(name):
    path = MAT + '/' + name
    m = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
    if m is None:
        m = AT.create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())
    else:
        clear(m)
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


# ------------------------------------------------------------------ terrain (and caves): flat, bold colour
# Base colour is the region palette (vertex rgb x1.5) or the Tint; slopes turn to a darker rock band; one very
# large, soft variation so big plains aren't a single flat swatch. No detail textures, no normal maps.
LAND_COLOR = r"""
float3 n = normalize(N);
float k = smoothstep(0.8, 0.6, n.z);
float big = Texture2DSample(SandTex, SandTexSampler, WP.xy / 90000.0 + 0.13).r;
float3 base = lerp(Tint.rgb, VC.rgb * 1.5, UseVC);
float3 col = lerp(base, base * RockTint.rgb, k);
col *= lerp(0.9, 1.08, big);
// the Salt Flats: palettes past neutral turn to a white salt crust
float wh = saturate(((VC.r + VC.g + VC.b) * 0.5 - 1.1) * 3.0) * UseVC;
col = lerp(col, float3(0.9, 0.91, 0.94) * lerp(0.92, 1.0, big), wh);
float hot = saturate((VC.r - 2.0 * (VC.g + VC.b) - 0.55) * 5.0) * UseVC;   // LAVA: the mesher marks lava rivers strong red
return lerp(col, float3(0.9, 0.22, 0.03), hot);
"""
LAND_ROUGH = r"""
float wet = (1.0 - saturate(VCA)) * UseVC;
return lerp(0.95, 0.45, wet);
"""


def land(name, cave):
    m = material(name)
    wp = expr(m, unreal.MaterialExpressionWorldPosition)
    nn = expr(m, unreal.MaterialExpressionVertexNormalWS)
    vc = expr(m, unreal.MaterialExpressionVertexColor)
    tint = vparam(m, 'Tint', (0.74, 0.32, 0.13) if not cave else (0.36, 0.2, 0.15))
    rtint = vparam(m, 'RockTint', (0.62, 0.55, 0.55))
    usevc = sparam(m, 'UseVC', 0.0)
    sparam(m, 'Sat', 1.0)   # kept so older code reading it still finds it
    col = custom(m, LAND_COLOR, [('SandTex', texobj(m, tex('T_aerial_sand_diff')), ''), ('WP', wp, ''), ('N', nn, ''),
                                 ('Tint', tint, ''), ('RockTint', rtint, ''), ('VC', vc, ''), ('UseVC', usevc, '')])
    rough = custom(m, LAND_ROUGH, [('VCA', vc, 'A'), ('UseVC', usevc, '')], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    MEL.connect_material_property(col, '', MP.MP_BASE_COLOR)
    MEL.connect_material_property(rough, '', MP.MP_ROUGHNESS)
    if not cave:
        # the Cinder Wastes' lava rivers glow (same marker as the base colour)
        lava = custom(m, r'''float hot = saturate((VC.r - 2.0 * (VC.g + VC.b) - 0.55) * 5.0) * UseVC;
float f = 0.75 + 0.25 * sin(T * 1.7 + WP.x * 0.004 + WP.y * 0.003);
return hot * float3(2.4, 0.5, 0.05) * f;''',
                      [('VC', vc, ''), ('WP', wp, ''), ('T', expr(m, unreal.MaterialExpressionTime), ''), ('UseVC', usevc, '')])
        MEL.connect_material_property(lava, '', MP.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(const(m, 0.2), '', MP.MP_SPECULAR)
    if cave:
        ao = custom(m, r'return lerp(1.0, 0.03, smoothstep(150.0, 900.0, -WP.z));', [('WP', wp, '')], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        MEL.connect_material_property(ao, '', MP.MP_AMBIENT_OCCLUSION)
    finish(m, name)


land('M_XTerrain', False)
land('M_XCave', True)

# ------------------------------------------------------------------ rock: two flat tones (dark sides, light tops) + bold strata
ROCK_COLOR = r"""
float3 n = normalize(N);
float3 c = lerp(C1.rgb, C2.rgb, smoothstep(0.35, 0.65, n.z * 0.5 + 0.5));
c *= (frac(WP.z / 260.0) < 0.5) ? 1.0 : 0.9;   // flat strata bands
return c;
"""
m = material('M_XRock')
wp = expr(m, unreal.MaterialExpressionWorldPosition); nn = expr(m, unreal.MaterialExpressionVertexNormalWS)
c = custom(m, ROCK_COLOR, [('WP', wp, ''), ('N', nn, ''), ('C1', vparam(m, 'Color', (0.3, 0.11, 0.06)), ''), ('C2', vparam(m, 'Color2', (0.78, 0.36, 0.16)), '')])
MEL.connect_material_property(c, '', MP.MP_BASE_COLOR)
MEL.connect_material_property(const(m, 0.92), '', MP.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.2), '', MP.MP_SPECULAR)
finish(m, 'M_XRock')

# ------------------------------------------------------------------ props and buildings: just the colour
m = material('M_XColor')
cp = vparam(m, 'Color', (0.5, 0.5, 0.5))
sparam(m, 'Wear', 0.0)
MEL.connect_material_property(cp, '', MP.MP_BASE_COLOR)
MEL.connect_material_property(sparam(m, 'Roughness', 0.75), '', MP.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.3), '', MP.MP_SPECULAR)
MEL.connect_material_property(sparam(m, 'Metallic', 0.0), '', MP.MP_METALLIC)
# optional self-light (0 = off): keeps comic clouds white on their shaded side
MEL.connect_material_property(custom(m, 'return C.rgb * G;', [('C', cp, ''), ('G', sparam(m, 'Glow', 0.0), '')]), '', MP.MP_EMISSIVE_COLOR)
finish(m, 'M_XColor')

# ------------------------------------------------------------------ water: bright teal, gentle ripples, light at grazing angles
WATER_N = r"""
float2 p = WP.xy / 100.0;
float2 a = Texture2DSample(NT, NTSampler, p / 11.0 + T * float2(0.021, 0.013)).rg * 2.0 - 1.0;
float2 b = Texture2DSample(NT, NTSampler, p / 37.0 - T * float2(0.011, 0.017)).rg * 2.0 - 1.0;
return normalize(float3((a * 0.4 + b * 0.35) * Chop, 1.0));
"""
WATER_C = r"""
float f = pow(1.0 - saturate(abs(dot(normalize(CV), float3(0, 0, 1)))), 3.0);
return lerp(Deep.rgb, Sky.rgb, f * 0.7);
"""
m = material('M_XWater')
m.set_editor_property('tangent_space_normal', False)
wp = expr(m, unreal.MaterialExpressionWorldPosition)
tm = expr(m, unreal.MaterialExpressionTime)
cv = expr(m, unreal.MaterialExpressionCameraVectorWS)
nr = custom(m, WATER_N, [('NT', texobj(m, tex('T_aerial_sand_nor_dx', True), True), ''), ('WP', wp, ''), ('T', tm, ''), ('Chop', sparam(m, 'Chop', 0.35), '')])
cc = custom(m, WATER_C, [('CV', cv, ''), ('Deep', vparam(m, 'Deep', (0.02, 0.42, 0.48)), ''), ('Sky', vparam(m, 'Sky', (0.45, 0.85, 0.92)), '')])
MEL.connect_material_property(cc, '', MP.MP_BASE_COLOR)
MEL.connect_material_property(nr, '', MP.MP_NORMAL)
MEL.connect_material_property(sparam(m, 'Roughness', 0.12), '', MP.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.5), '', MP.MP_SPECULAR)
# a little self-light so the sea reads bright teal even in shadow and at dusk
MEL.connect_material_property(custom(m, 'return Deep.rgb * 0.25;', [('Deep', vparam(m, 'Glow', (0.02, 0.42, 0.48)), '')]), '', MP.MP_EMISSIVE_COLOR)
finish(m, 'M_XWater')

# ------------------------------------------------------------------ ink: thick black outlines (post-process, after tonemapping)
# Depth (inverse-depth laplacian) + normal edges, ~2 px at 1080p and scaled with resolution. Kept out to long range
# so players, Rattlers and clouds stay outlined far away; only the far horizon fades.
INK = r"""
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float px = max(1.0, View.ViewSizeAndInvSize.y / 1080.0) * 1.6;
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
float de = smoothstep(0.03, 0.08, lap);
float near = 1.0 - smoothstep(6000.0, 30000.0, dmin);
float ne = smoothstep(0.2, 0.42, 1.0 - ndot) * near;
float fade = 1.0 - smoothstep(300000.0, 4000000.0, dmin);   // 3 km .. 40 km: far ridges and clouds keep a line
float e = saturate(max(de, ne)) * fade;
return lerp(Scene, float3(0.0, 0.0, 0.0), e * Strength);
"""
ink = EAL.load_asset(MAT + '/M_XInk') if EAL.does_asset_exist(MAT + '/M_XInk') else None
if ink is None:
    ink = AT.create_asset('M_XInk', MAT, unreal.Material, unreal.MaterialFactoryNew())
else:
    clear(ink)
ink.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
ink.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
st = MEL.create_material_expression(ink, unreal.MaterialExpressionSceneTexture, -700, 0)
st.set_editor_property('scene_texture_id', unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
cu = custom(ink, INK, [('Scene', st, 'Color'), ('Strength', sparam(ink, 'Strength', 0.95), '')])
MEL.connect_material_property(cu, '', MP.MP_EMISSIVE_COLOR)
finish(ink, 'M_XInk')


# ------------------------------------------------------------------ level instances: bold warm colours
def mi(name, params):
    inst = EAL.load_asset(MAT + '/' + name)
    if inst is None:
        log('skip missing ' + name)
        return
    for k, v in params.items():
        MEL.set_material_instance_vector_parameter_value(inst, k, unreal.LinearColor(v[0], v[1], v[2], 1))
    EAL.save_loaded_asset(inst)
    log('coloured ' + name)


mi('MI_Mesa', {'Color': (0.42, 0.13, 0.06), 'Color2': (0.85, 0.4, 0.16)})
mi('MI_Rock', {'Color': (0.3, 0.12, 0.07), 'Color2': (0.68, 0.33, 0.17)})
mi('MI_Spire', {'Color': (0.26, 0.08, 0.06), 'Color2': (0.6, 0.22, 0.12)})
mi('MI_Plant', {'Color': (0.25, 0.42, 0.12)})
mi('MI_Bulb', {'Color': (0.2, 0.95, 0.75)})
mi('MI_Planet', {'Color': (0.55, 0.45, 0.75)})
mi('MI_Moon', {'Color': (0.92, 0.88, 0.8)})
log('TOON DONE')
