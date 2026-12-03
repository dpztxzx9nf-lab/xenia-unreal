# v0.23: builds /Game/Xenia/Materials/M_XFlame (additive, unlit, soft-edged glowing flame blob).
# Run in the editor (no window):
#   UnrealEditor-Cmd.exe Xenia.uproject -run=pythonscript -script="<repo>/Tools/generators/gen_flame_mat.py" -unattended -nosplash
# Parameters: Color (vector), Glow (scalar). Bright in the middle, fading to nothing at the silhouette (Fresnel),
# with a slow upward-scrolling breakup so a stretched sphere reads as a licking flame, not a solid shape.
import unreal

PATH, NAME = '/Game/Xenia/Materials', 'M_XFlame'
full = PATH + '/' + NAME
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
if EAL.does_asset_exist(full):
    EAL.delete_asset(full)
tools = unreal.AssetToolsHelpers.get_asset_tools()
m = tools.create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property('two_sided', False)

col = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -1000, -200)
col.set_editor_property('parameter_name', 'Color')
col.set_editor_property('default_value', unreal.LinearColor(1.0, 0.45, 0.08, 1.0))
glow = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -1000, 0)
glow.set_editor_property('parameter_name', 'Glow')
glow.set_editor_property('default_value', 3.0)
wp = MEL.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -1000, 200)
nn = MEL.create_material_expression(m, unreal.MaterialExpressionVertexNormalWS, -1000, 300)
cam = MEL.create_material_expression(m, unreal.MaterialExpressionCameraVectorWS, -1000, 400)
tm = MEL.create_material_expression(m, unreal.MaterialExpressionTime, -1000, 500)
cu = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -600, 100)
cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
cu.set_editor_property('code', r"""
float f = saturate(dot(normalize(N), normalize(V)));
float core = pow(f, 2.2);
float3 p = WP / 60.0; p.z -= T * 2.2;
float n = sin(p.x * 3.1 + sin(p.z * 2.3)) * sin(p.y * 2.7 + p.z * 1.9) * 0.5 + 0.5;
float a = core * lerp(0.55, 1.0, n);
float3 hot = lerp(C.rgb, float3(1.0, 0.62, 0.22), core * core * 0.7);   // v0.23b: an orange core, not white
return hot * a * G;
""")
ins = []
for nm in ['C', 'G', 'WP', 'N', 'V', 'T']:
    ci = unreal.CustomInput(); ci.set_editor_property('input_name', nm); ins.append(ci)
cu.set_editor_property('inputs', ins)
MEL.connect_material_expressions(col, '', cu, 'C')
MEL.connect_material_expressions(glow, '', cu, 'G')
MEL.connect_material_expressions(wp, '', cu, 'WP')
MEL.connect_material_expressions(nn, '', cu, 'N')
MEL.connect_material_expressions(cam, '', cu, 'V')
MEL.connect_material_expressions(tm, '', cu, 'T')
MEL.connect_material_property(cu, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(m)
EAL.save_asset(full)
unreal.log('XeniaGen M_XFlame saved ' + full)
