"""Imports the models made by Tools/blender/build_models.py and builds their materials. Run in the Unreal Editor (Python).

exec this file, then: build(<folder with the FBX files>, <namespace of build_sky_materials.py>)
For the boss (Tools/blender/build_boss.py), after that: build_boss(<its folder>, <the same namespace>)
Delete Content/Models/SM_Boss*, M_BossPaint, MI_Window and MI_Burnt before starting the editor for it: the game's code loads
them at startup, and the editor crashes when a material held that way is rebuilt.
"""
import os
import unreal

FOLDER = '/Game/Models'
LIB = unreal.MaterialEditingLibrary

# Slot -> colour, roughness, metal, glow. 'Body' and 'Hot' have materials of their own.
PARTS = {
    'Glass': ((0.010, 0.013, 0.017), 0.08, 0.0, (0, 0, 0)),
    'Dark': ((0.006, 0.006, 0.007), 0.60, 0.0, (0, 0, 0)),
    'Metal': ((0.23, 0.20, 0.17), 0.38, 0.9, (0, 0, 0)),
    'Missile': ((0.42, 0.43, 0.43), 0.45, 0.0, (0, 0, 0)),
    'Shell': ((0.018, 0.021, 0.028), 0.58, 0.0, (0, 0, 0)),
    'Rubber': ((0.010, 0.010, 0.011), 0.80, 0.0, (0, 0, 0)),
    'Trim': ((0.16, 0.165, 0.175), 0.36, 0.85, (0, 0, 0)),
    'Red': ((0.42, 0.012, 0.008), 0.40, 0.0, (0, 0, 0)),
    'Light': ((0.01, 0.05, 0.03), 0.40, 0.0, (0.03, 0.50, 0.23)),
}

# Paint from the position on the aircraft (cm), so that no texture is needed.
PAINT_CODE = '''
FNoise N;
float2 Flat = abs(Normal.z) > 0.55 ? P.xy : P.xz + float2(37.0, 0.0);
// Two greys in large soft patches, lighter below.
const float Patch = smoothstep(0.40, 0.52, N.Layers(P.xy * 0.0042 + P.z * 0.002 + 60.0, 3));
float3 Paint = lerp(float3(0.040, 0.054, 0.078), float3(0.082, 0.102, 0.135), Patch);
Paint = lerp(Paint, float3(0.135, 0.155, 0.185), smoothstep(0.25, 0.75, -Normal.z));
// Panels laid like bricks; the gaps fade out before they get smaller than a pixel.
// Rows differ in width: bend the scale they are counted on.
Flat.y += 34.0 * sin(Flat.y * 0.021) + 17.0 * sin(Flat.y * 0.047 + 2.0);
const float Row = floor(Flat.y / 88.0);
const float Length = 110.0 + 260.0 * N.Hash(float2(Row + 9.0, 4.0));
const float Along = Flat.x / Length + N.Hash(float2(Row, 2.0)) * 7.0;
const float2 Gap = float2(abs(frac(Along + 0.5) - 0.5) * Length, abs(frac(Flat.y / 88.0 + 0.5) - 0.5) * 88.0);
const float Pixel = max(length(fwidth(P)) * 0.6, 0.01);
const float Line = (1.0 - smoothstep(0.4, 0.4 + Pixel, min(Gap.x, Gap.y))) * saturate(1.4 / Pixel);
Paint *= 1.0 - 0.42 * Line;
Paint *= 0.955 + 0.09 * N.Hash(float2(floor(Along), Row));
// Streaks along the airflow, soot around the engines.
Paint *= 0.80 + 0.36 * N.Layers(float2(P.x * 0.006, Flat.y * 0.09) + 11.0, 3);
Paint *= lerp(1.0, 0.45, smoothstep(-560.0, -720.0, P.x) * step(abs(P.y), 170.0));
// Markings: red fin tips and a wing band, black radome and anti-glare panel.
const float Red = max(step(238.0, P.z) * step(P.x, -400.0), step(abs(abs(P.y) - 505.0), 16.0) * step(P.x, 0.0) * step(P.z, 60.0));
Paint = lerp(Paint, float3(0.19, 0.012, 0.009), Red);
Paint = lerp(Paint, float3(0.016, 0.018, 0.022), max(smoothstep(716.0, 718.0, P.x), step(565.0, P.x) * step(abs(P.y), 17.0) * step(0.3, Normal.z)));
return Paint;
'''

# The same idea for something a hundred times as large. Returns colour and roughness.
BOSS_PAINT_CODE = '''
FNoise N;
const float Pixel = max(length(fwidth(P)) * 0.6, 0.01);
float2 Flat = abs(Normal.z) > 0.55 ? P.xy : P.xz + float2(370.0, 0.0);
const float Patch = smoothstep(0.36, 0.56, N.Layers(P.xy * 0.00042 + 31.0, 4));
float3 Paint = lerp(float3(0.115, 0.130, 0.152), float3(0.190, 0.208, 0.232), Patch);
Paint = lerp(Paint, Paint * 1.25, smoothstep(0.25, 0.75, -Normal.z));
float Rough = 0.50;
// Panels in two sizes: sections of the hull, and the sheets they are made of.
for (int Size = 0; Size < 2; ++Size)
{
    const float Wide = Size == 0 ? 2600.0 : 520.0;
    const float Row = floor(Flat.y / Wide);
    const float Length = Wide * (1.2 + 2.0 * N.Hash(float2(Row + 9.0, 4.0 + Size)));
    const float Along = Flat.x / Length + N.Hash(float2(Row, 2.0 + Size)) * 7.0;
    const float2 Gap = float2(abs(frac(Along + 0.5) - 0.5) * Length, abs(frac(Flat.y / Wide + 0.5) - 0.5) * Wide);
    const float Half = Size == 0 ? 22.0 : 6.0;
    const float Line = (1.0 - smoothstep(Half, Half + Pixel, min(Gap.x, Gap.y))) * saturate(3.0 * Half / Pixel);
    const float Shade = N.Hash(float2(floor(Along) + 50.0, Row));
    // Sheets too small to be seen one by one would only flicker.
    const float Seen = saturate(Wide / (Pixel * 6.0) - 0.5);
    Paint *= (1.0 - 0.5 * Line) * lerp(1.0, 0.86 + 0.28 * Shade, Seen);
    Rough += (Shade - 0.5) * 0.16 * Seen;
}
// Dirt drawn back by the airflow, soot before the engines.
const float Dirt = N.Layers(float2(P.x * 0.00035, Flat.y * 0.0042) + 11.0, 4);
Paint *= 0.62 + 0.72 * Dirt;
Rough += (0.5 - Dirt) * 0.25;
// Worn red bands across the outer wings and a light line beside them.
const float Out = abs(P.y);
const float Worn = smoothstep(0.30, 0.42, N.Layers(P.xy * 0.0016 + 5.0, 4));
Paint = lerp(Paint, float3(0.24, 0.016, 0.011) * (0.6 + 0.6 * Dirt), Worn * step(34200.0, Out) * step(Out, 36400.0));
Paint = lerp(Paint, float3(0.40, 0.41, 0.40) * (0.6 + 0.6 * Dirt), Worn * step(33500.0, Out) * step(Out, 33900.0));
return float4(Paint, clamp(Rough, 0.25, 0.85));
'''

FLAME_CODE = '''
const float Back = saturate(-P.x);
const float Facing = saturate(dot(Normal, View));
const float Flicker = 0.85 + 0.15 * sin(Time * 71.0 + P.x * 19.0) * sin(Time * 43.0);
const float Alpha = (1.0 - Back) * (0.25 + 0.75 * Facing) * Flicker;
return Alpha + InterleavedGradientNoise(Parameters.SvPosition.xy, float(ResolvedView.StateFrameIndexMod8)) - 0.5;
'''

FLAME_COLOR = '''
const float Back = saturate(-P.x);
// White-hot at the nozzle, blue-violet along the middle, orange at the end.
const float3 Color = lerp(lerp(float3(1.0, 0.72, 0.45), float3(0.55, 0.42, 1.0), smoothstep(0.0, 0.35, Back)), float3(1.0, 0.36, 0.10), smoothstep(0.35, 0.9, Back));
return Color * lerp(14.0, 5.0, Back);
'''


def local_position(sky, material, x, y):
    node = sky['node']
    world = node(material, unreal.MaterialExpressionWorldPosition, x - 300, y)
    local = node(material, unreal.MaterialExpressionTransformPosition, x, y, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                 transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    LIB.connect_material_expressions(world, '', local, '')
    return local


def build_materials(sky):
    node, custom, fresh = sky['node'], sky['custom'], sky['fresh_material']
    prop = unreal.MaterialProperty
    float1, float3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
    made = {}

    part = fresh('M_Part', FOLDER)
    color = node(part, unreal.MaterialExpressionVectorParameter, -500, 0, parameter_name='Color', default_value=unreal.LinearColor(0.1, 0.1, 0.1, 1))
    glow = node(part, unreal.MaterialExpressionVectorParameter, -500, 200, parameter_name='Glow', default_value=unreal.LinearColor(0, 0, 0, 1))
    LIB.connect_material_property(color, '', prop.MP_BASE_COLOR)
    LIB.connect_material_property(glow, '', prop.MP_EMISSIVE_COLOR)
    LIB.connect_material_property(sky['scalar'](part, 'Roughness', 0.5, -500, 400), '', prop.MP_ROUGHNESS)
    LIB.connect_material_property(sky['scalar'](part, 'Metallic', 0.0, -500, 500), '', prop.MP_METALLIC)
    LIB.connect_material_property(sky['scalar'](part, 'Specular', 0.5, -500, 600), '', prop.MP_SPECULAR)
    LIB.recompile_material(part)
    unreal.EditorAssetLibrary.save_loaded_asset(part)

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, (rgb, roughness, metal, light) in PARTS.items():
        path = f'{FOLDER}/MI_{name}'
        instance = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else tools.create_asset(f'MI_{name}', FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        LIB.set_material_instance_parent(instance, part)
        LIB.set_material_instance_vector_parameter_value(instance, 'Color', unreal.LinearColor(*rgb, 1))
        LIB.set_material_instance_vector_parameter_value(instance, 'Glow', unreal.LinearColor(*light, 1))
        LIB.set_material_instance_scalar_parameter_value(instance, 'Roughness', roughness)
        LIB.set_material_instance_scalar_parameter_value(instance, 'Metallic', metal)
        # Low sun on black plastic would shine like brass.
        LIB.set_material_instance_scalar_parameter_value(instance, 'Specular', 0.15 if name in ('Shell', 'Rubber', 'Dark') else 0.5)
        LIB.update_material_instance(instance)
        unreal.EditorAssetLibrary.save_loaded_asset(instance)
        made[name] = instance

    jet = fresh('M_JetPaint', FOLDER)
    normal = node(jet, unreal.MaterialExpressionVertexNormalWS, -1200, 200)
    turned = node(jet, unreal.MaterialExpressionTransform, -900, 200, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    LIB.connect_material_expressions(normal, '', turned, '')
    paint = custom(jet, sky['NOISE_CODE'] + PAINT_CODE, float3, {'P': (local_position(sky, jet, -900, 0), ''), 'Normal': (turned, '')}, -500, 0)
    LIB.connect_material_property(paint, '', prop.MP_BASE_COLOR)
    LIB.connect_material_property(node(jet, unreal.MaterialExpressionConstant, -500, 300, r=0.44), '', prop.MP_ROUGHNESS)
    LIB.connect_material_property(node(jet, unreal.MaterialExpressionConstant, -500, 400, r=0.15), '', prop.MP_METALLIC)
    made['Body'] = jet

    flame = fresh('M_Flame', FOLDER)
    flame.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    flame.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    flame.set_editor_property('opacity_mask_clip_value', 0.5)
    # The model is one metre long; the code wants 0 to -1.
    position = custom(flame, 'return P * 0.01;', float3, {'P': (local_position(sky, flame, -1200, 0), '')}, -900, 0)
    inputs = {'P': (position, ''), 'Normal': (node(flame, unreal.MaterialExpressionPixelNormalWS, -900, 200), ''),
              'View': (node(flame, unreal.MaterialExpressionCameraVectorWS, -900, 300), ''), 'Time': (node(flame, unreal.MaterialExpressionTime, -900, 400), '')}
    LIB.connect_material_property(custom(flame, FLAME_CODE, float1, inputs, -500, 200), '', prop.MP_OPACITY_MASK)
    LIB.connect_material_property(custom(flame, FLAME_COLOR, float3, {'P': (position, '')}, -500, 0), '', prop.MP_EMISSIVE_COLOR)

    hot = fresh('M_Hot', FOLDER)
    hot.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    LIB.connect_material_property(node(hot, unreal.MaterialExpressionConstant3Vector, -500, 0, constant=unreal.LinearColor(9, 3.0, 0.8, 1)), '', prop.MP_EMISSIVE_COLOR)
    made['Hot'] = hot

    for material in (jet, flame, hot):
        LIB.recompile_material(material)
        unreal.EditorAssetLibrary.save_loaded_asset(material)
    return made, flame


def import_mesh(source, file, materials):
    name = file[:-4]
    options = unreal.FbxImportUI()
    options.set_editor_property('import_mesh', True)
    options.set_editor_property('import_as_skeletal', False)
    options.set_editor_property('import_materials', False)
    options.set_editor_property('import_textures', False)
    options.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = options.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    for key, value in {'filename': f'{source}/{file}', 'destination_path': FOLDER, 'destination_name': name, 'automated': True, 'replace_existing': True, 'save': False, 'options': options}.items():
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(f'{FOLDER}/{name}')
    slots = [str(slot.get_editor_property('material_slot_name')) for slot in mesh.get_editor_property('static_materials')]
    for index, slot in enumerate(slots):
        mesh.set_material(index, materials[slot])
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    box = mesh.get_bounding_box()
    print('IMPORTED', name, slots, box.min, box.max)


def files_in(source):
    return sorted(f for f in os.listdir(source) if f.endswith('.fbx'))


def build(source, sky):
    materials, flame = build_materials(sky)
    for file in files_in(source):
        import_mesh(source, file, {'Hot': flame} if file == 'SM_Flame.fbx' else materials)
    print('ASSETS', [str(a) for a in unreal.EditorAssetLibrary.list_assets(FOLDER)])


def build_boss(source, sky):
    """Only what the boss adds; the other materials must be there already."""
    node, prop = sky['node'], unreal.MaterialProperty
    hull = sky['fresh_material']('M_BossPaint', FOLDER)
    normal = node(hull, unreal.MaterialExpressionVertexNormalWS, -1200, 200)
    turned = node(hull, unreal.MaterialExpressionTransform, -900, 200, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    LIB.connect_material_expressions(normal, '', turned, '')
    paint = sky['custom'](hull, sky['NOISE_CODE'] + BOSS_PAINT_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT4, {'P': (local_position(sky, hull, -900, 0), ''), 'Normal': (turned, '')}, -600, 0)
    color = node(hull, unreal.MaterialExpressionComponentMask, -300, 0, r=True, g=True, b=True, a=False)
    rough = node(hull, unreal.MaterialExpressionComponentMask, -300, 200, r=False, g=False, b=False, a=True)
    LIB.connect_material_expressions(paint, '', color, '')
    LIB.connect_material_expressions(paint, '', rough, '')
    LIB.connect_material_property(color, '', prop.MP_BASE_COLOR)
    LIB.connect_material_property(rough, '', prop.MP_ROUGHNESS)
    LIB.connect_material_property(node(hull, unreal.MaterialExpressionConstant, -300, 400, r=0.25), '', prop.MP_METALLIC)
    LIB.recompile_material(hull)
    unreal.EditorAssetLibrary.save_loaded_asset(hull)

    materials = {name: unreal.load_asset(f'{FOLDER}/MI_{name}') for name in PARTS}
    materials.update(Hull=hull, Hot=unreal.load_asset(f'{FOLDER}/M_Hot'))
    for name, rgb, light, roughness in (('Window', (0.02, 0.02, 0.02), (6.0, 3.5, 1.4), 0.3), ('Burnt', (0.012, 0.011, 0.010), (0, 0, 0), 0.9)):
        path = f'{FOLDER}/MI_{name}'
        made = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(f'MI_{name}', FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        LIB.set_material_instance_parent(made, unreal.load_asset(f'{FOLDER}/M_Part'))
        LIB.set_material_instance_vector_parameter_value(made, 'Color', unreal.LinearColor(*rgb, 1))
        LIB.set_material_instance_vector_parameter_value(made, 'Glow', unreal.LinearColor(*light, 1))
        LIB.set_material_instance_scalar_parameter_value(made, 'Roughness', roughness)
        LIB.update_material_instance(made)
        unreal.EditorAssetLibrary.save_loaded_asset(made)
        materials[name] = made
    for file in files_in(source):
        import_mesh(source, file, materials)
