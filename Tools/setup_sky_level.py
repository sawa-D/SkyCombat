"""Places the sky in the open level and sets its light and colours. Run after build_sky_materials.py; does not save the level."""
import unreal

ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def find(class_name, label=None):
    for actor in ACTORS.get_all_level_actors():
        if actor.get_class().get_name() == class_name and label in (None, actor.get_actor_label()):
            return actor
    return None


def configure(target, **properties):
    for key, value in properties.items():
        target.set_editor_property(key, value)


def setup(cloud_material, dome_material, sea_material):
    old = find('VolumetricCloud')
    if old:
        ACTORS.destroy_actor(old)

    scape = find('SkyCloudscape')
    if not scape:
        scape = ACTORS.spawn_actor_from_class(unreal.SkyCloudscape, unreal.Vector(0, 0, 0))
        scape.set_actor_label('Cloudscape')
    scape.set_editor_property('cloud_material', cloud_material)
    configure(scape.get_component_by_class(unreal.VolumetricCloudComponent),
              tracing_max_distance=45.0, tracing_start_max_distance=45.0,
              tracing_max_distance_mode=unreal.VolumetricCloudTracingMaxDistanceMode.DISTANCE_FROM_POINT_OF_VIEW,
              view_sample_count_scale=24.0, shadow_view_sample_count_scale=1.2, shadow_tracing_distance=3.0,
              sky_light_cloud_bottom_occlusion=0.6, stop_tracing_transmittance_threshold=0.01,
              use_per_sample_atmospheric_light_transmittance=True)
    scape.rebuild()

    dome = find('StaticMeshActor', 'SkyDome')
    if not dome:
        dome = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
        dome.set_actor_label('SkyDome')
    mesh = unreal.load_asset('/Engine/EngineSky/SM_SkySphere')
    radius = mesh.get_bounds().box_extent.x
    part = dome.static_mesh_component
    part.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    part.set_static_mesh(mesh)
    part.set_material(0, dome_material)
    part.set_cast_shadow(False)
    part.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    dome.set_actor_scale3d(unreal.Vector(1, 1, 1) * (60000000.0 / radius))

    find('StaticMeshActor', 'Sea').static_mesh_component.set_material(0, sea_material)

    # Late afternoon: low, warm sun ahead and to the right of the start direction.
    sun = find('DirectionalLight')
    sun.set_actor_rotation(unreal.Rotator(pitch=-13.0, yaw=-145.0, roll=0.0), False)
    configure(sun.get_component_by_class(unreal.DirectionalLightComponent),
              intensity=10.0, light_color=unreal.Color(r=255, g=244, b=228, a=255), cloud_scattered_luminance_scale=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    configure(find('SkyAtmosphere').get_component_by_class(unreal.SkyAtmosphereComponent),
              mie_scattering_scale=0.006, mie_anisotropy=0.82, aerial_pespective_view_distance_scale=1.0)
    configure(find('ExponentialHeightFog').get_component_by_class(unreal.ExponentialHeightFogComponent), fog_density=0.004)

    # Start above the low clouds, in the open space between the towers.
    find('PlayerStart').set_actor_location(unreal.Vector(0, 0, 210000), False, False)

    volume = find('PostProcessVolume')
    volume.set_editor_property('unbound', True)
    settings = volume.get_editor_property('settings')
    # Fixed exposure, so that the picture does not pump while flying in and out of clouds.
    for key, value in dict(auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL,
                           auto_exposure_apply_physical_camera_exposure=False,
                           auto_exposure_bias=EXPOSURE,
                           motion_blur_amount=0.15,
                           bloom_intensity=0.6,
                           color_contrast=unreal.Vector4(1.08, 1.08, 1.08, 1.0),
                           color_saturation=unreal.Vector4(1.12, 1.12, 1.12, 1.0)).items():
        settings.set_editor_property('override_' + key, True)
        settings.set_editor_property(key, value)
    volume.set_editor_property('settings', settings)
    return scape


EXPOSURE = 0.65
