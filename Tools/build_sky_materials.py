"""Builds the sky materials. Run in the Unreal Editor (Python), then save.

The materials are generated so that their code can be read and compared as text.
"""
import unreal

FOLDER = '/Game/Environment'
LIB = unreal.MaterialEditingLibrary

# Keep in step with FSkyCloudField::SampleDensity in Source/SkyCombat/Sky/SkyCloudField.cpp.
# P is the world position in cm. Returns (may contain cloud, distance to the rough shape in metres, distance inside a blown hole).
SHAPE_CODE = '''
const float3 M = P * 0.01;
const float2 UV = M.xy / 40960.0 + 0.5;
const float W = clamp(M.z / 8000.0, 0.005, 0.995);
const float D = (1.0 - 2.0 * Texture3DSampleLevel(Shape, ShapeSampler, float3(UV, W), 0).r) * 640.0;
const float Limit = 0.5 * (BulgeDepth + DetailDepth);
// Holes blown by bombs: centre and radius in metres. Only looked at where there is cloud to blow away.
float Inside = -100000.0;
[branch]
if (HoleCount > 0.5 && D < Limit)
{
    const float4 Holes[4] = { Hole0, Hole1, Hole2, Hole3 };
    for (int Index = 0; Index < int(HoleCount + 0.5); ++Index) { Inside = max(Inside, Holes[Index].w - distance(M, Holes[Index].xyz)); }
}
return float4(D < Limit && Inside < 0.25 * DetailDepth ? 1.0 : 0.0, D, Inside, 0.0);
'''

DENSITY_CODE = '''
const float3 M = P * 0.01;
float D = Field.y;
const float Bulge = Texture3DSampleLevel(Noise, NoiseSampler, M / 2600.0, 0).r;
const float Detail = Texture3DSampleLevel(Noise, NoiseSampler, M / 830.0, 0).g;
D += (0.5 - Bulge) * BulgeDepth + (0.5 - Detail) * DetailDepth;
// The edge of a hole is ragged like the cloud itself.
D = max(D, Field.z + (0.5 - Detail) * DetailDepth * 0.5);
float Density = saturate(-D / EdgeSoftness);
// Wisps on nearby cloud only; far away they would be smaller than a pixel.
const float Near = saturate(1.0 - Distance / 400000.0);
if (Near > 0.0 && Density > 0.0 && Density < 1.0)
{
    const float Fine = Texture3DSampleLevel(Noise, NoiseSampler, M / 210.0, 0).g;
    Density = saturate(Density - Fine * 0.55 * Near * (1.0 - Density));
}
// Creases between bulges trap light: slightly darker there, so that front-lit clouds keep their form.
const float Raised = saturate((Bulge * 0.65 + Detail * 0.35 - 0.30) / 0.35);
// Thinner within 300 m of the camera: full-strength cloud there fades within a step or two, which looks grainy.
const float Thinning = lerp(NearExtinction, 1.0, smoothstep(0.0, 30000.0, Distance));
return float2(Density * Density * Extinction * Thinning, lerp(0.86, 0.995, Raised));
'''

FLASH_CODE = '''
if (Flash.w <= 0.0) { return float3(0.0, 0.0, 0.0); }
const float Away = distance(P * 0.01, Flash.xyz) / 260.0;
// White only: the cloud material is grey to be cheap, and only the red part of this counts.
return float3(1.0, 1.0, 1.0) * Extinction * Flash.w / (1.0 + Away * Away) * saturate(2.0 - Away * 0.2);
'''


def fresh_material(name, folder=FOLDER):
    path = f'{folder}/{name}'
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        LIB.delete_all_material_expressions(material)
        return material
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def node(material, cls, x, y, **properties):
    expression = LIB.create_material_expression(material, cls, x, y)
    for key, value in properties.items():
        expression.set_editor_property(key, value)
    return expression


def scalar(material, name, value, x, y):
    return node(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def custom(material, code, output, inputs, x, y):
    """inputs: name -> (expression, output name)"""
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    expression = node(material, unreal.MaterialExpressionCustom, x, y, code=code, output_type=output, inputs=pins)
    for name, (source, pin) in inputs.items():
        if not LIB.connect_material_expressions(source, pin, expression, name):
            raise RuntimeError(f'could not connect {name}')
    return expression


def volume(material, name, asset, x, y):
    return node(material, unreal.MaterialExpressionTextureObjectParameter, x, y, parameter_name=name,
                texture=unreal.load_asset(asset), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)


def build_clouds():
    m = fresh_material('M_SkyCloudscape')
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property('material_domain', unreal.MaterialDomain.MD_VOLUME)
    m.set_editor_property('used_with_volumetric_cloud', True)
    placeholder = '/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced'
    position = node(m, unreal.MaterialExpressionWorldPosition, -1400, 0)
    camera = node(m, unreal.MaterialExpressionCameraPositionWS, -1400, 120)
    distance = node(m, unreal.MaterialExpressionDistance, -1200, 100)
    LIB.connect_material_expressions(position, '', distance, 'A')
    LIB.connect_material_expressions(camera, '', distance, 'B')
    shape = volume(m, 'Shape', placeholder, -1400, 300)
    noise = volume(m, 'Noise', placeholder, -1400, 550)
    bulge = scalar(m, 'BulgeDepth', 420.0, -1400, 800)
    detail = scalar(m, 'DetailDepth', 190.0, -1400, 900)
    soft = scalar(m, 'EdgeSoftness', 95.0, -1400, 1000)
    extinction = scalar(m, 'Extinction', 0.035, -1400, 1100)
    near = scalar(m, 'NearExtinction', 0.25, -1400, 1200)

    float4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4
    float1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    # Set by ASkyCloudscape::ApplyHoles; as many as FSkyCloudField::MaxHoles.
    holes = {f'Hole{index}': (node(m, unreal.MaterialExpressionVectorParameter, -1700, index * 200, parameter_name=f'Hole{index}', default_value=unreal.LinearColor(0, 0, 0, -100000)), 'RGBA') for index in range(4)}
    holes['HoleCount'] = (scalar(m, 'HoleCount', 0.0, -1700, 1700), '')
    field = custom(m, SHAPE_CODE, float4, {'P': (position, ''), 'Shape': (shape, ''), 'BulgeDepth': (bulge, ''), 'DetailDepth': (detail, ''), **holes}, -900, 300)
    advanced = node(m, unreal.MaterialExpressionVolumetricAdvancedMaterialOutput, 0, 500,
                    const_phase_g=0.72, const_phase_g2=-0.15, const_phase_blend=0.45,
                    multi_scattering_approximation_octave_count=1,
                    const_multi_scattering_contribution=0.85, const_multi_scattering_occlusion=0.12,
                    const_multi_scattering_eccentricity=0.35,
                    ground_contribution=False, gray_scale_material=True, ray_march_volume_shadow=True)
    if not LIB.connect_material_expressions(field, '', advanced, 'ConservativeDensity'):
        raise RuntimeError('conservative density: ' + str(LIB.get_material_expression_input_names(advanced)))
    stored = node(m, unreal.MaterialExpressionVolumetricAdvancedMaterialInput, -900, 600)
    cloud = custom(m, DENSITY_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT2, {
        'P': (position, ''), 'Field': (stored, 'ConservativeDensity as Float4'), 'Noise': (noise, ''), 'Distance': (distance, ''),
        'BulgeDepth': (bulge, ''), 'DetailDepth': (detail, ''), 'EdgeSoftness': (soft, ''), 'Extinction': (extinction, ''), 'NearExtinction': (near, '')}, -500, 600)
    # Sky light fades with depth and towards the underside, which gives the shaded side its form.
    occlusion = custom(m, 'return saturate(0.25 + 0.55 * saturate((P.z * 0.01 - 700.0) / 3500.0) + 0.45 * saturate(1.0 + Field.y / 260.0));', float1,
                       {'P': (position, ''), 'Field': (stored, 'ConservativeDensity as Float4')}, -500, 900)
    LIB.connect_material_property(occlusion, '', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    density = node(m, unreal.MaterialExpressionComponentMask, -250, 600, r=True, g=False, b=False, a=False)
    albedo = node(m, unreal.MaterialExpressionComponentMask, -250, 0, r=False, g=True, b=False, a=False)
    LIB.connect_material_expressions(cloud, '', density, '')
    LIB.connect_material_expressions(cloud, '', albedo, '')
    LIB.connect_material_property(albedo, '', unreal.MaterialProperty.MP_BASE_COLOR)
    LIB.connect_material_property(density, '', unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    # Lit up by an explosion. Real lights do not reach these clouds. Set by ASkyCloudscape::SetFlash: place and brightness.
    flash = custom(m, FLASH_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, {
        'P': (position, ''), 'Extinction': (density, ''),
        'Flash': (node(m, unreal.MaterialExpressionVectorParameter, -500, 1100, parameter_name='Flash', default_value=unreal.LinearColor(0, 0, 0, 0)), 'RGBA')}, -100, 900)
    LIB.connect_material_property(flash, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    LIB.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


NOISE_CODE = '''
struct FNoise
{
    float Hash(float2 V)
    {
        // Whole-number maths: a fractional hash left visible seams between cells.
        uint2 K = uint2(int2(V)) * uint2(1597334677u, 3812015801u);
        uint H = (K.x ^ K.y) * 1597334677u;
        return float((H ^ (H >> 15)) & 0xffffffu) / 16777215.0;
    }
    float Value(float2 V)
    {
        const float2 I = floor(V); float2 F = frac(V); F = F * F * (3.0 - 2.0 * F);
        return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + float2(1, 1)), F.x), F.y);
    }
    float Layers(float2 V, int Count)
    {
        float Sum = 0.0, Weight = 0.5;
        for (int Index = 0; Index < Count; ++Index) { Sum += Value(V) * Weight; V = float2(0.8 * V.x - 0.6 * V.y, 0.6 * V.x + 0.8 * V.y) * 2.07 + 17.3; Weight *= 0.5; }
        return Sum;
    }
};
'''

# High, thin cirrus painted on the sky itself, 9 km up. Streaks follow one wind direction.
CIRRUS_CODE = NOISE_CODE + '''
FNoise N;
const float3 Dir = normalize(P - Eye);
const float Up = max(Dir.z, 0.001);
const float2 Plane = (Eye.xy * 0.00001 + Dir.xy / (Up + 0.06) * 8.0);
const float2 Along = float2(0.82, 0.57);
float2 Q = float2(dot(Plane, Along), dot(Plane, float2(-Along.y, Along.x)));
Q.y += (N.Layers(Q * 0.06 + 40.0, 2) - 0.4) * 5.0;
const float Patches = smoothstep(0.34, 0.62, N.Layers(Q * float2(0.05, 0.09), 3));
const float Streaks = N.Layers(Q * float2(0.22, 0.75) + 9.0, 5);
const float Fibres = N.Layers(Q * float2(0.7, 3.2), 4);
float Cover = Patches * smoothstep(0.34, 0.86, Streaks * 0.78 + Fibres * 0.30);
Cover *= smoothstep(0.03, 0.22, Dir.z) * Amount;
const float Facing = saturate(dot(Dir, Sun));
const float3 Lit = SunColor * (0.055 + 0.10 * pow(Facing, 6.0) + 0.25 * pow(Facing, 60.0));
return Sky * (1.0 - 0.25 * Cover) + Lit * Cover;
'''


def build_sky_dome():
    m = fresh_material('M_SkyDome')
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('is_sky', True)
    m.set_editor_property('two_sided', True)
    position = node(m, unreal.MaterialExpressionWorldPosition, -900, 0)
    eye = node(m, unreal.MaterialExpressionCameraPositionWS, -900, 100)
    luminance = node(m, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -900, 200)
    disk = node(m, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -900, 300)
    sun = node(m, unreal.MaterialExpressionSkyAtmosphereLightDirection, -900, 400)
    color = node(m, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, -900, 500)
    LIB.connect_material_expressions(eye, '', color, 'WorldPosition')
    amount = scalar(m, 'CirrusAmount', 0.8, -900, 600)
    cirrus = custom(m, CIRRUS_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, {
        'P': (position, ''), 'Eye': (eye, ''), 'Sky': (luminance, ''), 'Sun': (sun, ''), 'SunColor': (color, ''), 'Amount': (amount, '')}, -500, 100)
    total = node(m, unreal.MaterialExpressionAdd, -200, 100)
    LIB.connect_material_expressions(cirrus, '', total, 'A')
    LIB.connect_material_expressions(disk, '', total, 'B')
    LIB.connect_material_property(total, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    LIB.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def build_sea():
    """Two wave sizes that flatten out with distance, so that the sea does not shimmer or show its tiling from high up."""
    m = fresh_material('M_Sea')
    position = node(m, unreal.MaterialExpressionWorldPosition, -1200, 0)
    eye = node(m, unreal.MaterialExpressionCameraPositionWS, -1200, 150)
    time = node(m, unreal.MaterialExpressionTime, -1200, 250)
    waves = node(m, unreal.MaterialExpressionTextureObjectParameter, -1200, 350, parameter_name='Waves',
                 texture=unreal.load_asset(FOLDER + '/T_SeaNormal'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    code = '''
const float2 M = P.xy * 0.01;
const float Far = distance(P, Eye) * 0.01;
float2 Slope = 0.0;
Slope += UnpackNormalMap(Texture2DSample(Waves, WavesSampler, M / 61.0 + T * float2(0.020, 0.011))).xy * exp(-Far / 700.0);
Slope += UnpackNormalMap(Texture2DSample(Waves, WavesSampler, M.yx / 337.0 - T * float2(0.006, 0.009))).xy * 0.55 * exp(-Far / 4500.0);
Slope += UnpackNormalMap(Texture2DSample(Waves, WavesSampler, M / 1730.0 + T * 0.0015)).xy * 0.22;
return normalize(float3(Slope * 0.55, 1.0));
'''
    normal = custom(m, code, unreal.CustomMaterialOutputType.CMOT_FLOAT3, {'P': (position, ''), 'Eye': (eye, ''), 'T': (time, ''), 'Waves': (waves, '')}, -700, 200)
    color = node(m, unreal.MaterialExpressionConstant3Vector, -400, 0, constant=unreal.LinearColor(0.006, 0.030, 0.050, 1))
    roughness = node(m, unreal.MaterialExpressionConstant, -400, 100, r=0.24)
    m.set_editor_property('tangent_space_normal', False)
    LIB.connect_material_property(color, '', unreal.MaterialProperty.MP_BASE_COLOR)
    LIB.connect_material_property(roughness, '', unreal.MaterialProperty.MP_ROUGHNESS)
    LIB.connect_material_property(normal, '', unreal.MaterialProperty.MP_NORMAL)
    LIB.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


# Drawn over the finished picture. Panels are fixed to the aircraft: 45 degrees wide, 40 degrees high.
MONITOR_CODE = NOISE_CODE + '''
FNoise N;
const float2 S = UV * 2.0 - 1.0;
const float3 View = float3(1.0, S.x * TanHalfFov, -S.y * TanHalfFov * ViewSize.y / ViewSize.x);
const float3 Dir = normalize(View.x * Forward + View.y * Right + View.z * Up);
const float2 Angle = float2(atan2(Dir.y, Dir.x), asin(clamp(Dir.z, -1.0, 1.0))) * 57.29578;
const float2 Panel = float2(45.0, 40.0);
const float2 Cell = frac(Angle / Panel + 0.5);
// Degrees to the nearest seam, measured on screen so that lines keep their width.
float2 Edge = min(Cell, 1.0 - Cell) * Panel;
Edge.x *= cos(Angle.y / 57.29578);
const float DegreesPerPixel = TanHalfFov * 2.0 / ViewSize.x * 57.29578 * View.x / dot(View, View);
const float Near = min(Edge.x, Edge.y);
const float Seam = 1.0 - smoothstep(0.6, 1.6, Near / DegreesPerPixel);
// The cockpit itself stands in front of the monitors.
const float Outside = Depth > 300.0 ? 1.0 : 0.0;

// Frost creeps in from the edges of every panel.
const float Soft = N.Layers(Angle * 0.35 + 200.0, 4);
// Needles: noise stretched along two directions.
const float2 Turned = float2(Angle.x + Angle.y, Angle.x - Angle.y) * 0.707;
const float Needles = max(N.Layers(Turned * float2(0.5, 4.0) + 300.0, 3), N.Layers(Turned * float2(4.0, 0.5) + 500.0, 3));
const float Crystal = Soft * 0.55 + Needles * 0.55;
const float Reach = Ice * 17.0;
const float Frost = saturate((Reach - Near + (Crystal - 0.5) * 16.0 * saturate(Ice * 4.0)) / (5.0 + Reach * 0.7)) * saturate(Ice * 3.0);

// Damage. Column 4 is straight behind, on both sides of the wrap.
float2 At = floor(Angle / Panel + 0.5);
At.x = At.x < -3.5 ? 4.0 : At.x;
const float3 Panels[8] = { Panel0, Panel1, Panel2, Panel3, Panel4, Panel5, Panel6, Panel7 };
float State = 0.0;
for (int Index = 0; Index < 8; ++Index)
{
    if (abs(Panels[Index].x - At.x) + abs(Panels[Index].y - At.y) < 0.5) { State = Panels[Index].z; }
}
const float2 Id = At + 20.0;
const float Tick = floor(Time * 18.0);
// Lasting trouble comes in fits; a fresh hit shakes every picture on that side.
const float Fit = smoothstep(0.35, 0.75, N.Value(float2(Time * 1.7 + Id.x * 7.0, Id.y * 13.0)));
float Trouble = State >= 1.0 ? 1.0 : State * (0.25 + 0.75 * Fit);
Trouble = max(Trouble, HitPulse * HitPulse * (0.2 + 0.8 * smoothstep(-0.2, 0.8, dot(Dir, HitDirection)))) * Outside;
float3 Picture = Scene.rgb;

// Speed: the rim of the view streams away from where the aircraft is heading. The middle stays sharp for aiming.
const float Rush = Flow * smoothstep(0.55, 1.25, length(S * float2(1.0, 0.8))) * Outside;
if (Rush > 0.01)
{
    const float Jitter = N.Hash(floor(UV * ViewSize) + floor(frac(Time) * 60.0) * 61.0);
    float4 Sum = float4(Picture, 1.0);
    for (int Step = 0; Step < 8; ++Step)
    {
        const float3 Back = Dir + Heading * (0.06 * Rush * (Step + Jitter) / 8.0);
        const float2 Flat = float2(dot(Back, Right), -dot(Back, Up) * ViewSize.x / ViewSize.y) / (max(dot(Back, Forward), 0.05) * TanHalfFov);
        const float2 Spot = clamp(Flat * 0.5 + 0.5, 0.002, 0.998);
        // Leave the cockpit and its softened outline out, or they would smear into the sky.
        float Nearest = 1.0e9;
        for (int Corner = 0; Corner < 4; ++Corner)
        {
            const float2 Beside = Spot + float2(Corner & 1 ? 2.0 : -2.0, Corner & 2 ? 2.0 : -2.0) / ViewSize;
            Nearest = min(Nearest, SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(Beside, 0.002, 0.998), 1), 1, false).r);
        }
        const float Clear = Nearest > 300.0 ? 1.0 : 0.0;
        Sum += float4(SceneTextureLookup(ViewportUVToSceneTextureUV(Spot, 14), 14, false).rgb, 1.0) * Clear;
    }
    Picture = Sum.rgb / Sum.a;
}
if (Trouble > 0.01)
{
    // Bands of the picture slip sideways, colours come apart.
    const float Band = floor(Cell.y * 26.0);
    const float Slip = N.Hash(float2(Band + Id.x * 31.0, Tick + Id.y * 17.0));
    const float Coarse = N.Hash(float2(floor(Cell.y * 5.0) + Id.x * 11.0, floor(Tick / 3.0) + Id.y));
    const float Shift = ((Slip - 0.5) * step(1.0 - 0.55 * Trouble, Slip) + (Coarse - 0.5) * step(1.0 - 0.35 * Trouble, Coarse)) * 0.10 * Trouble;
    const float Split = 0.004 * Trouble;
    const float2 Middle = clamp(UV + float2(Shift, 0.0), 0.002, 0.998);
    Picture.r = SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(Middle + float2(Split, 0.0), 0.002, 0.998), 14), 14, false).r;
    Picture.g = SceneTextureLookup(ViewportUVToSceneTextureUV(Middle, 14), 14, false).g;
    Picture.b = SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(Middle - float2(Split, 0.0), 0.002, 0.998), 14), 14, false).b;
    const float Lines = 0.5 + 0.5 * sin(Cell.y * 900.0);
    Picture *= 1.0 - 0.30 * Trouble * Lines;
    const float Grain = N.Hash(floor(UV * ViewSize / 2.0) + Tick * 61.0);
    Picture = lerp(Picture, Grain * 0.55, 0.35 * Trouble * Trouble);
    // Whole-picture dropouts just before it fails.
    Picture *= State >= 1.0 && N.Hash(float2(Tick, Id.x + Id.y * 9.0)) > 0.62 ? 0.15 : 1.0;
}

if (Rush > 0.01)
{
    // Thin streaks of air passing by, in lanes around the heading. They lie in space, so they lengthen and speed up towards the rim.
    const float Lanes = 140.0;
    const float3 AxisA = normalize(cross(Heading, abs(Heading.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0)));
    const float3 AxisB = cross(Heading, AxisA);
    const float2 Around = float2(dot(Dir, AxisA), dot(Dir, AxisB));
    const float Out = max(length(Around), 0.02);
    const float Turned = atan2(Around.y, Around.x) / 6.28318 * Lanes;
    const float Lane = floor(Turned);
    const float Along = dot(Dir, Heading) / Out * (0.4 + 1.6 * N.Hash(float2(Lane + 200.0, 7.0))) + Travel;
    const float Place = frac(Along);
    const float Shown = step(0.65, N.Hash(float2(Lane + 200.0, floor(Along) + 100.0)));
    const float Body = smoothstep(0.0, 0.2, Place) * (1.0 - smoothstep(0.2, 0.5, Place));
    const float Pixels = abs(frac(Turned) - 0.5) * 360.0 / Lanes * Out / DegreesPerPixel;
    Picture = lerp(Picture, 1.0, saturate(0.20 * Rush * Shown * Body * (1.0 - smoothstep(0.4, 1.8, Pixels))));
}

// Water from cloud. Drops settle on the glass, then run towards the ground, which tells up from down without a horizon.
if (Wet > 0.01 && Outside > 0.0)
{
    const float2 DropCell = float2(7.5, 7.5);
    const float2 Rad = Angle / 57.29578;
    const float3 East = float3(-sin(Rad.x), cos(Rad.x), 0.0);
    const float3 North = float3(-sin(Rad.y) * cos(Rad.x), -sin(Rad.y) * sin(Rad.x), cos(Rad.y));
    const float2 Fall = float2(dot(Pull, East), dot(Pull, North));
    const float Slope = min(length(Fall), 1.0);
    const float2 Way = Fall / max(length(Fall), 0.001);
    const float2 Base = floor(Angle / DropCell);
    float Best = 0.0, Streak = 0.0;
    float2 Inside = 0.0, Lens = 0.0;
    for (int Item = 0; Item < 9; ++Item)
    {
        const float2 Place = Base + float2(Item % 3 - 1, Item / 3 - 1);
        // 48 cells go once around.
        const float2 Key = float2(fmod(Place.x + 240.0, 48.0), Place.y + 50.0);
        const float Clock = Time / (1.6 + 2.4 * N.Hash(Key)) + N.Hash(Key + float2(60.0, 0.0));
        const float Age = frac(Clock);
        const float2 Life = Key + floor(Clock) * float2(131.0, 57.0);
        // Few, small drops at first. They grow in and shrink away as the amount of water changes, instead of popping.
        const float Amount = saturate((Wet * 0.85 - N.Hash(Life)) * 8.0) * lerp(0.6, 1.0, saturate(Wet));
        if (Amount <= 0.0) { continue; }
        const float Size = N.Hash(Life + float2(0.0, 300.0));
        const float2 Start = (Place + float2(N.Hash(Life + float2(300.0, 0.0)), N.Hash(Life + float2(300.0, 300.0)))) * DropCell;
        const float2 Offset = (Angle - Start) * float2(cos(Rad.y), 1.0);
        const float Ran = Slope * (2.5 + 4.0 * Size) * smoothstep(0.3, 1.0, Age);
        const float Along = dot(Offset, Way);
        const float Across = dot(Offset, float2(-Way.y, Way.x));
        const float Radius = (0.28 + 0.42 * Size) * smoothstep(0.0, 0.12, Age) * (1.0 - smoothstep(0.88, 1.0, Age)) * Amount + 0.001;
        // Longer on the side it comes from.
        const float2 Local = float2(Across, (Along - Ran) * (Along < Ran ? 0.65 : 1.0)) / Radius;
        const float Body = saturate((1.0 - length(Local)) * 4.0);
        if (Body > Best)
        {
            Best = Body;
            Inside = Local;
            Lens = Offset - Way * Ran;
        }
        const float Track = Along > 0.0 && Along < Ran ? Along / Ran : 0.0;
        Streak = max(Streak, Track * (1.0 - smoothstep(0.25, 0.55, abs(Across) / Radius)) * (1.0 - smoothstep(0.8, 1.0, Age)) * Amount);
    }
    Picture = lerp(Picture, Picture * 1.06 + 0.035, Streak);
    if (Best > 0.0)
    {
        // A drop is a small lens: it shows its surroundings upside down, so it is dark on top and bright underneath.
        const float3 Bent = Dir - (East * Lens.x + North * Lens.y) * (3.5 / 57.29578);
        const float2 Flat = float2(dot(Bent, Right), -dot(Bent, Up) * ViewSize.x / ViewSize.y) / (max(dot(Bent, Forward), 0.05) * TanHalfFov);
        const float2 Spot = clamp(Flat * 0.5 + 0.5, 0.002, 0.998);
        float3 Through = SceneTextureLookup(ViewportUVToSceneTextureUV(Spot, 14), 14, false).rgb * (0.88 + 0.30 * Inside.y);
        const float2 Glint = Inside - float2(-0.25, -0.40);
        Through += 0.30 * exp(-dot(Glint, Glint) * 14.0);
        Picture = lerp(Picture, Through, Best);
    }
}

float3 Color = Picture * (1.0 - 0.22 * Seam * Outside);
Color = lerp(Color, float3(0.80, 0.87, 0.93) * (0.70 + 0.40 * Crystal), Frost * 0.88 * Outside);
if (State > 1.0)
{
    // Dead glass: almost black, a little lighter at the rim, with cracks running out from where it was hit.
    const float2 Spot = (Cell - 0.5 + float2(0.2 * sign(At.x), 0.0) - (float2(N.Hash(Id), N.Hash(Id + 50.0)) - 0.5) * 0.4) * Panel;
    const float Away = length(Spot);
    const float Turn = atan2(Spot.y, Spot.x) / 6.28318 * 13.0 + (N.Value(Spot * 0.22 + 30.0) - 0.5) * 0.7 + (N.Value(Spot * 1.3 + 70.0) - 0.5) * 0.9 / (2.0 + Away);
    const float Ray = abs(frac(Turn) - 0.5) * Away * 0.48;
    const float Length = 5.0 + 15.0 * N.Hash(float2(floor(Turn) + 40.0, Id.x));
    const float Crack = (1.0 - smoothstep(0.5, 1.7, Ray / DegreesPerPixel)) * saturate((Length - Away) / 4.0);
    const float Rim = exp(-Near * 0.9);
    float3 Dead = float3(0.055, 0.062, 0.072) * (0.6 + 0.8 * Soft) + float3(0.10, 0.115, 0.13) * Rim;
    Dead += float3(0.34, 0.38, 0.42) * Crack;
    // A faint flash now and then, so that it reads as a broken screen.
    Dead += float3(0.12, 0.16, 0.18) * step(0.975, N.Hash(float2(Tick, Id.x * 3.0 + Id.y))) * step(0.6, N.Hash(float2(floor(Cell.y * 60.0), Tick)));
    Color = lerp(Color, Dead, saturate(State - 1.0) * Outside);
}
return Color;
'''


def build_monitors():
    m = fresh_material('M_Monitors', '/Game/Cockpit')
    m.set_editor_property('material_domain', unreal.MaterialDomain.MD_POST_PROCESS)
    m.set_editor_property('blendable_location', unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    scene = node(m, unreal.MaterialExpressionSceneTexture, -900, 0, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    depth = node(m, unreal.MaterialExpressionSceneDepth, -900, 200)
    screen = node(m, unreal.MaterialExpressionScreenPosition, -900, 300)
    size = node(m, unreal.MaterialExpressionViewSize, -900, 400)
    inputs = {'Scene': (scene, 'Color'), 'Depth': (depth, ''), 'UV': (screen, 'ViewportUV'), 'ViewSize': (size, '')}
    for index, (name, value) in enumerate({'Forward': (1, 0, 0), 'Right': (0, 1, 0), 'Up': (0, 0, 1)}.items()):
        inputs[name] = (node(m, unreal.MaterialExpressionVectorParameter, -900, 650 + index * 200, parameter_name=name, default_value=unreal.LinearColor(*value, 0)), '')
    inputs['TanHalfFov'] = (scalar(m, 'TanHalfFov', 1.19, -900, 1250), '')
    inputs['Ice'] = (scalar(m, 'Ice', 0.0, -900, 1350), '')
    inputs['Time'] = (node(m, unreal.MaterialExpressionTime, -900, 1450), '')
    inputs['HitPulse'] = (scalar(m, 'HitPulse', 0.0, -900, 1550), '')
    inputs['HitDirection'] = (node(m, unreal.MaterialExpressionVectorParameter, -900, 1650, parameter_name='HitDirection', default_value=unreal.LinearColor(1, 0, 0, 0)), '')
    # Set from speed by ASkyFlightPawn::UpdateMonitors: strength, distance flown, and direction of flight in the aircraft's axes.
    inputs['Flow'] = (scalar(m, 'Flow', 0.0, -900, 1850), '')
    inputs['Travel'] = (scalar(m, 'Travel', 0.0, -900, 1950), '')
    inputs['Heading'] = (node(m, unreal.MaterialExpressionVectorParameter, -900, 2050, parameter_name='Heading', default_value=unreal.LinearColor(1, 0, 0, 0)), '')
    # Set from the cloud around the aircraft: amount of water, and which way it runs in the aircraft's axes.
    inputs['Wet'] = (scalar(m, 'Wet', 0.0, -900, 2250), '')
    inputs['Pull'] = (node(m, unreal.MaterialExpressionVectorParameter, -900, 2350, parameter_name='Pull', default_value=unreal.LinearColor(0, 0, -1, 0)), '')
    # FSkyCockpitDamage: column, row, state (0-1 disturbed, 1-2 going dark).
    for index in range(8):
        inputs[f'Panel{index}'] = (node(m, unreal.MaterialExpressionVectorParameter, -1200, index * 200, parameter_name=f'Panel{index}', default_value=unreal.LinearColor(99, 99, 0, 0)), '')
    output = custom(m, MONITOR_CODE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs, -400, 200)
    LIB.connect_material_property(output, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    LIB.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m
