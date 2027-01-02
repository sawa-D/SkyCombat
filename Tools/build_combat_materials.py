"""Builds the materials for smoke, fire, blast waves and glowing things. Uses the helpers in build_sky_materials.py."""
import unreal

FOLDER = '/Game/Combat'
LIB = unreal.MaterialEditingLibrary

# Soft edge by dropping pixels in a pattern that changes every frame; the engine's anti-aliasing blends it.
# Unlike real transparency it hides correctly behind and inside the clouds.
SMOKE_CODE = '''
const float Facing = saturate(dot(Normal, View));
float Alpha = smoothstep(0.05, 0.75, Facing);
// Puffs are ragged, each in its own way; the pieces of a trail (no seed) stay smooth, or the streak would fall apart.
// Looked up by direction from the middle, so that it fits puffs of any size.
if (Seed > 0.0)
{
    const float3 Place = Normal * 0.16 + Seed * float3(7.3, 3.1, 5.7);
    const float Lumps = 0.65 * Texture3DSampleLevel(Noise, NoiseSampler, Place, 0).r + 0.35 * Texture3DSampleLevel(Noise, NoiseSampler, Place * 2.7, 0).r;
    Alpha = smoothstep(0.0, 0.55, Facing - 1.25 * (1.0 - smoothstep(0.25, 0.75, Lumps)));
}
Alpha *= Opacity;
return Alpha + InterleavedGradientNoise(Parameters.SvPosition.xy, float(ResolvedView.StateFrameIndexMod8)) - 0.5;
'''

# A lump of fire: white-hot inside and torn at the edge, then it cools through orange and dark red to soot while holes eat it away.
FIRE_CODE = '''
const float Facing = saturate(dot(Normal, View));
// Drifts through the noise, so that the fire churns.
const float3 Place = Normal * 0.17 + Seed * float3(7.3, 3.1, 5.7) + float3(0.0, 0.0, -0.13 * Progress);
const float Lumps = 0.55 * Texture3DSampleLevel(Noise, NoiseSampler, Place, 0).r + 0.3 * Texture3DSampleLevel(Noise, NoiseSampler, Place * 2.6, 0).r + 0.15 * Texture3DSampleLevel(Noise, NoiseSampler, Place * 6.1, 0).r;
const float Full = smoothstep(0.3, 0.72, Lumps);
const float Alpha = smoothstep(0.0, 0.3, Facing - 0.8 * (1.0 - Full) - 1.3 * smoothstep(0.45, 1.0, Progress));
const float Warmth = saturate(Heat * pow(saturate(1.0 - Progress), 1.3) + (Full - 0.6) * (0.35 + 0.5 * Progress) - 0.25 * (1.0 - Facing));
float3 Color = lerp(float3(0.03, 0.018, 0.012), float3(2.4, 0.3, 0.03), smoothstep(0.0, 0.25, Warmth));
Color = lerp(Color, float3(9.0, 1.9, 0.18), smoothstep(0.2, 0.6, Warmth));
Color = lerp(Color, float3(42.0, 21.0, 6.5), smoothstep(0.65, 1.0, Warmth));
return float4(Color, Alpha + InterleavedGradientNoise(Parameters.SvPosition.xy, float(ResolvedView.StateFrameIndexMod8)) - 0.5);
'''

# A thin shell of squeezed air: only seen edge-on.
SHOCK_CODE = '''
const float Facing = saturate(dot(Normal, View));
// Fades again at the very edge, which would show the corners of the mesh.
return float3(0.8, 0.92, 1.0) * Strength * pow(1.0 - Facing, 4.0) * smoothstep(0.12, 0.5, Facing) * 4.0;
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
    seed = instance_data(sky, smoke, 2, 0.0, 800)
    noise = sky['volume'](smoke, 'Noise', '/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced', -900, 950)
    mask = custom(smoke, SMOKE_CODE, float1, {'Normal': (normal, ''), 'View': (view, ''), 'Opacity': (opacity, ''), 'Seed': (seed, ''), 'Noise': (noise, '')}, -500, 100)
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

    fire = fresh('M_Fire', FOLDER)
    fire.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    fire.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    fire.set_editor_property('opacity_mask_clip_value', 0.5)
    fire.set_editor_property('used_with_instanced_static_meshes', True)
    burning = custom(fire, FIRE_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT4, {
        'Normal': (node(fire, unreal.MaterialExpressionPixelNormalWS, -900, 0), ''), 'View': (node(fire, unreal.MaterialExpressionCameraVectorWS, -900, 100), ''),
        'Progress': (instance_data(sky, fire, 0, 0.1, 200), ''), 'Heat': (instance_data(sky, fire, 1, 1.0, 350), ''), 'Seed': (instance_data(sky, fire, 2, 0.5, 500), ''),
        'Noise': (sky['volume'](fire, 'Noise', '/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced', -900, 650), '')}, -500, 100)
    flame = node(fire, unreal.MaterialExpressionComponentMask, -250, 50, r=True, g=True, b=True, a=False)
    edge = node(fire, unreal.MaterialExpressionComponentMask, -250, 200, r=False, g=False, b=False, a=True)
    LIB.connect_material_expressions(burning, '', flame, '')
    LIB.connect_material_expressions(burning, '', edge, '')
    LIB.connect_material_property(flame, '', prop.MP_EMISSIVE_COLOR)
    LIB.connect_material_property(edge, '', prop.MP_OPACITY_MASK)

    shock = fresh('M_Shock', FOLDER)
    shock.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    shock.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    shock.set_editor_property('used_with_instanced_static_meshes', True)
    LIB.connect_material_property(custom(shock, SHOCK_CODE, float3, {
        'Normal': (node(shock, unreal.MaterialExpressionPixelNormalWS, -900, 0), ''), 'View': (node(shock, unreal.MaterialExpressionCameraVectorWS, -900, 100), ''),
        'Strength': (instance_data(sky, shock, 0, 1.0, 200), '')}, -500, 100), '', prop.MP_EMISSIVE_COLOR)

    for material in (smoke, glow, fire, shock):
        LIB.recompile_material(material)
        unreal.EditorAssetLibrary.save_loaded_asset(material)
    return smoke, glow, fire, shock
