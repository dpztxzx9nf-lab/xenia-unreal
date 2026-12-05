# Lava for the Cinder Wastes (December 5, 2026): patches M_XTerrain in place (whichever generator built it).
# A vertex colour that is strongly red with almost no green or blue (the mesher's lava rivers) paints molten rock
# and glows (emissive, slowly pulsing), so lava reads by day and lights the night. Run once; safe to re-run.
#   UnrealEditor-Cmd.exe Xenia.uproject -ExecutePythonScript="<repo>/Tools/generators/patch_lava_terrain.py" -unattended -nullrhi -nosplash
# Done token: "XeniaGen LAVA DONE".
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty
HOT = 'float hot = saturate((VC.r - 2.0 * (VC.g + VC.b) - 0.55) * 5.0) * UseVC;   // LAVA: the mesher marks lava rivers pure red (1, 0.05, 0)\n'
OLD_HOT = 'saturate((VC.r - VC.g - VC.b - 0.8) * 4.0)'
NEW_HOT = 'saturate((VC.r - 2.0 * (VC.g + VC.b) - 0.55) * 5.0)'

m = EAL.load_asset('/Game/Xenia/Materials/M_XTerrain')
col = MEL.get_material_property_input_node(m, MP.MP_BASE_COLOR)
code = col.get_editor_property('code')
if OLD_HOT in code:
    col.set_editor_property('code', code.replace(OLD_HOT, NEW_HOT)); code = col.get_editor_property('code')
    unreal.log('XeniaGen LAVA base colour marker updated')
emn = MEL.get_material_property_input_node(m, MP.MP_EMISSIVE_COLOR)
if emn is not None and 'float3(6.0, 1.3, 0.12)' in emn.get_editor_property('code'):
    emn.set_editor_property('code', emn.get_editor_property('code').replace('float3(6.0, 1.3, 0.12)', 'float3(2.4, 0.5, 0.05)'))
    unreal.log('XeniaGen LAVA glow toned down')
if emn is not None and OLD_HOT in emn.get_editor_property('code'):
    emn.set_editor_property('code', emn.get_editor_property('code').replace(OLD_HOT, NEW_HOT))
    unreal.log('XeniaGen LAVA emissive marker updated')
if 'LAVA' not in code:
    i = code.rstrip().rfind('return col;')
    if i < 0:
        raise RuntimeError('M_XTerrain base colour node has no "return col;"')
    code = code[:i] + HOT + 'return lerp(col, float3(0.9, 0.22, 0.03), hot);\n'
    col.set_editor_property('code', code)
    unreal.log('XeniaGen LAVA base colour patched')
if MEL.get_material_property_input_node(m, MP.MP_EMISSIVE_COLOR) is None:
    vc = MEL.create_material_expression(m, unreal.MaterialExpressionVertexColor, -1100, 2600)
    wp = MEL.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -1100, 2740)
    t = MEL.create_material_expression(m, unreal.MaterialExpressionTime, -1100, 2880)
    uv = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -1100, 3020)
    uv.set_editor_property('parameter_name', 'UseVC')
    uv.set_editor_property('default_value', 0.0)
    em = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 2700)
    em.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n in ('VC', 'WP', 'T', 'UseVC'):
        ci = unreal.CustomInput(); ci.set_editor_property('input_name', n); ins.append(ci)
    em.set_editor_property('inputs', ins)
    em.set_editor_property('code', HOT + 'float f = 0.75 + 0.25 * sin(T * 1.7 + WP.x * 0.004 + WP.y * 0.003);\nreturn hot * float3(2.4, 0.5, 0.05) * f;\n')
    MEL.connect_material_expressions(vc, '', em, 'VC')
    MEL.connect_material_expressions(wp, '', em, 'WP')
    MEL.connect_material_expressions(t, '', em, 'T')
    MEL.connect_material_expressions(uv, '', em, 'UseVC')
    MEL.connect_material_property(em, '', MP.MP_EMISSIVE_COLOR)
    unreal.log('XeniaGen LAVA emissive added')
MEL.recompile_material(m)
EAL.save_loaded_asset(m)
unreal.log('XeniaGen LAVA DONE')
