import unreal as u
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
level.load_level('/Game/Minigames/SafeCracking/L_SafeCracking')
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
for actor in actors.get_all_level_actors():
    if isinstance(actor,u.TextRenderActor): actor.set_actor_rotation(u.Rotator(pitch=0,yaw=180,roll=0),False)
    if isinstance(actor,u.DirectionalLight):
        actor.set_actor_rotation(u.Rotator(pitch=-48,yaw=-35,roll=0),False)
        actor.light_component.set_editor_property('intensity',1.2)
    if isinstance(actor,u.RectLight):
        actor.set_actor_rotation(u.Rotator(pitch=-25,yaw=0,roll=0),False)
        actor.light_component.set_editor_property('intensity',35.0)

    if isinstance(actor,u.StaticMeshActor):
        mesh=actor.static_mesh_component.static_mesh
        if mesh and '/FAB/' in mesh.get_path_name():
            actor.set_actor_rotation(u.Rotator(pitch=0,yaw=actor.get_actor_location().y%360,roll=0),False)
        if actor.get_actor_label()=='Forest clearing':
            actor.set_actor_scale3d(u.Vector(500,500,.5))
    if isinstance(actor,u.PostProcessVolume):
        settings=actor.get_editor_property('settings')
        settings.set_editor_property('auto_exposure_bias',0.0)
        settings.set_editor_property('override_auto_exposure_apply_physical_camera_exposure',True)
        settings.set_editor_property('auto_exposure_apply_physical_camera_exposure',False)
        actor.set_editor_property('settings',settings)
    if actor.get_actor_label().startswith('Striped canopy'):
        actor.set_actor_rotation(u.Rotator(pitch=9,yaw=0,roll=0),False)
u.get_editor_subsystem(u.UnrealEditorSubsystem).set_level_viewport_camera_info(u.Vector(-1700,-1450,1000),u.Rotator(pitch=-24,yaw=40,roll=0))
level.save_current_level()
u.log('SAFE_LIGHTING_REFINED')
