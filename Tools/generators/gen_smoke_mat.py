# v0.11: builds /Game/Xenia/Materials/M_XSmoke (lit translucent smoke with soft edges).
# Run in the editor (no window):
#   UnrealEditor-Cmd.exe Xenia.uproject -run=pythonscript -script="<repo>/Tools/generators/gen_smoke_mat.py" -unattended -nosplash
# Parameters: Color (vector), Opacity (scalar). Soft at the edge (Fresnel) and where it meets the ground (DepthFade).
import unreal

PATH, NAME = '/Game/Xenia/Materials', 'M_XSmoke'
full = PATH + '/' + NAME
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
if EAL.does_asset_exist(full):
    EAL.delete_asset(full)
tools = unreal.AssetToolsHelpers.get_asset_tools()
m = tools.create_asset(NAME, PATH, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
m.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)

col = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -800, -100)
col.set_editor_property('parameter_name', 'Color')
col.set_editor_property('default_value', unreal.LinearColor(0.2, 0.2, 0.2, 1.0))
op = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -800, 150)
op.set_editor_property('parameter_name', 'Opacity')
op.set_editor_property('default_value', 0.6)
fres = MEL.create_material_expression(m, unreal.MaterialExpressionFresnel, -800, 300)
fres.set_editor_property('exponent', 2.0)
inv = MEL.create_material_expression(m, unreal.MaterialExpressionOneMinus, -600, 300)
MEL.connect_material_expressions(fres, '', inv, '')
mul = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -450, 200)
MEL.connect_material_expressions(op, '', mul, 'A')
MEL.connect_material_expressions(inv, '', mul, 'B')
fade = MEL.create_material_expression(m, unreal.MaterialExpressionDepthFade, -250, 200)
fade.set_editor_property('fade_distance_default', 150.0)
MEL.connect_material_expressions(mul, '', fade, 'Opacity')
MEL.connect_material_property(col, '', unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(fade, '', unreal.MaterialProperty.MP_OPACITY)
MEL.recompile_material(m)
EAL.save_asset(full)
unreal.log('XeniaGen M_XSmoke saved ' + full)
