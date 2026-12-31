"""Builds the materials for smoke, glowing things and the enemy jet. Uses the helpers in build_sky_materials.py."""
import unreal

FOLDER = '/Game/Combat'
LIB = unreal.MaterialEditingLibrary

# Soft edge by dropping pixels in a pattern that changes every frame; the engine's anti-aliasing blends it.
# Unlike real transparency it hides correctly behind and inside the clouds.
SMOKE_CODE = '''
const float Facing = saturate(dot(Normal, View));
const float Alpha = Opacity * smoothstep(0.05, 0.75, Facing);
return Alpha + InterleavedGradientNoise(Parameters.SvPosition.xy, float(ResolvedView.StateFrameIndexMod8)) - 0.5;
'''


def instance_data(sky, material, index, default, y):
    return sky['node'](material, unreal.MaterialExpressionPerInstanceCustomData, -900, y, data_index=index, const_default_value=default)


def build(sky):
    """sky: the namespace of build_sky_materials.py"""
    node, custom, fresh = sky['node'], sky['custom'], sky['fresh_material']
    prop = unreal.MaterialProperty
    float1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    float3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

    smoke = fresh('M_Smoke', FOLDER)
    smoke.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    smoke.set_editor_property('opacity_mask_clip_value', 0.5)
    smoke.set_editor_property('used_with_instanced_static_meshes', True)
    normal = node(smoke, unreal.MaterialExpressionPixelNormalWS, -900, 0)
    view = node(smoke, unreal.MaterialExpressionCameraVectorWS, -900, 100)
    opacity = instance_data(sky, smoke, 0, 1.0, 200)
    brightness = instance_data(sky, smoke, 1, 0.8, 350)
    mask = custom(smoke, SMOKE_CODE, float1, {'Normal': (normal, ''), 'View': (view, ''), 'Opacity': (opacity, '')}, -500, 100)
    color = custom(smoke, 'return float3(1.0, 1.0, 1.0) * Brightness;', float3, {'Brightness': (brightness, '')}, -500, 350)
    # Some light of its own, because smoke scatters light around to its shaded side.
    fill = custom(smoke, 'return float3(0.75, 0.85, 1.0) * Brightness * 0.55;', float3, {'Brightness': (brightness, '')}, -500, 500)
    rough = node(smoke, unreal.MaterialExpressionConstant, -500, 650, r=1.0)
    dull = node(smoke, unreal.MaterialExpressionConstant, -500, 750, r=0.0)
    for source, target in ((mask, prop.MP_OPACITY_MASK), (color, prop.MP_BASE_COLOR), (fill, prop.MP_EMISSIVE_COLOR), (rough, prop.MP_ROUGHNESS), (dull, prop.MP_SPECULAR)):
        LIB.connect_material_property(source, '', target)

    glow = fresh('M_Glow', FOLDER)
    glow.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    glow.set_editor_property('used_with_instanced_static_meshes', True)
    channels = {name: (instance_data(sky, glow, index, 10.0, index * 150), '') for index, name in enumerate('RGB')}
    LIB.connect_material_property(custom(glow, 'return float3(R, G, B);', float3, channels, -500, 100), '', prop.MP_EMISSIVE_COLOR)

    jet = fresh('M_Jet', FOLDER)
    paint = node(jet, unreal.MaterialExpressionVectorParameter, -500, 0, parameter_name='Color', default_value=unreal.LinearColor(0.10, 0.115, 0.135, 1))
    LIB.connect_material_property(paint, '', prop.MP_BASE_COLOR)
    for value, target, y in ((0.42, prop.MP_ROUGHNESS, 200), (0.35, prop.MP_METALLIC, 300)):
        LIB.connect_material_property(node(jet, unreal.MaterialExpressionConstant, -500, y, r=value), '', target)

    for material in (smoke, glow, jet):
        LIB.recompile_material(material)
        unreal.EditorAssetLibrary.save_loaded_asset(material)
    return smoke, glow, jet
