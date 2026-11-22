import unreal as u
import math

ROOT='/Game/Minigames/SafeCracking'
tools=u.AssetToolsHelpers.get_asset_tools()
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
path=ROOT+'/L_SafeCracking'
if u.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError('L_SafeCracking already exists; refusing to overwrite a level.')

def blueprint(name,parent,folder=''):
    destination=ROOT+('/'+folder if folder else '')
    existing=u.load_asset(destination+'/'+name)
    if existing: return existing
    factory=u.WidgetBlueprintFactory() if issubclass(parent,u.UserWidget) else u.BlueprintFactory()
    factory.set_editor_property('parent_class',parent)
    bp=tools.create_asset(name,destination,None,factory)
    u.EditorAssetLibrary.save_loaded_asset(bp)
    return bp

blueprint('BP_CrackableSafe',u.CrackableSafe)
blueprint('BP_SafeRaceManager',u.SafeRaceManager)
blueprint('BP_SafeCrackingPawn',u.SafeCrackingPawn)
blueprint('WBP_SafeCracking',u.SafeCrackingWidget,'UI')
blueprint('WBP_CombinationDial',u.CombinationDial,'UI')
blueprint('WBP_SafeLeaderboardEntry',u.SafeLeaderboardEntry,'UI')

level.new_level(path)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property('default_game_mode',u.SafeRaceGameMode)
mat=u.load_asset(ROOT+'/Art/M_SafePaint')
def material(name,color):
    asset=tools.create_asset(name,ROOT+'/Art',u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    u.MaterialEditingLibrary.set_material_instance_parent(asset,mat)
    u.MaterialEditingLibrary.set_material_instance_vector_parameter_value(asset,'Color',u.LinearColor(*color,1))
    u.EditorAssetLibrary.save_loaded_asset(asset)
    return asset
cream=material('MI_Canvas',(.76,.65,.42))
red=material('MI_CarnivalRed',(.48,.055,.045))
green=material('MI_ForestFloor',(.15,.26,.065))
dark=material('MI_StageWood',(.08,.12,.115))
gold=material('MI_Brass',(.72,.43,.1))
cube=u.load_asset(ROOT+'/Art/SM_SafeBevel') or u.load_asset('/Engine/BasicShapes/Cube')
cylinder=u.load_asset('/Engine/BasicShapes/Cylinder')

def mesh(name,location,scale,material,shape=cube,rotation=u.Rotator()):
    actor=actors.spawn_actor_from_class(u.StaticMeshActor,u.Vector(*location),rotation)
    actor.set_actor_label(name)
    comp=actor.static_mesh_component
    comp.set_static_mesh(shape); comp.set_material(0,material)
    actor.set_actor_scale3d(u.Vector(*scale))
    return actor
def text(name,location,size=28):
    actor=actors.spawn_actor_from_class(u.TextRenderActor,u.Vector(*location),u.Rotator(pitch=0,yaw=180,roll=0))
    actor.text_render.set_text(name)
    actor.text_render.set_world_size(size)
    actor.text_render.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
    actor.text_render.set_text_render_color(u.Color(255,226,163,255))
    return actor

mesh('Forest clearing',(0,0,-25),(34,35,.5),green)
mesh('Raised timber stage',(0,0,0),(11,21,.4),dark)
mesh('Cream front fascia',(-540,0,0),(.2,21,.6),cream)
for i in range(4):
    y=(i-1.5)*450
    mesh('Station rug '+str(i+1),(-110,y,24),(6.8,3.7,.06),red if i%2 else cream)
    safe=actors.spawn_actor_from_class(u.CrackableSafe,u.Vector(0,y,28))
    safe.set_editor_property('station',i)
    safe.set_actor_label('Safe station '+str(i+1))
    safe.set_actor_location(u.Vector(0,y,28),False,False)
    start=actors.spawn_actor_from_class(u.PlayerStart,u.Vector(-260,y,122))
    start.set_editor_property('player_start_tag',str(i))
    text('0'+str(i+1),(170,y,310),52)
    mesh('Station backdrop',(190,y,155),(.3,4.2,3.1),dark)
    for side in (-1,1): mesh('Brass post',(170,y+side*205,200),(.13,.13,4),gold,cylinder)
    # A striped carnival awning ties the safe booth to the other minigames.
    for stripe in range(7):
        mesh('Striped canopy',(90,y-180+stripe*60,376),(4, .6,.11),red if stripe%2 else cream,rotation=u.Rotator(pitch=9,yaw=0,roll=0))
text('CRACK THE SAFE',(210,0,470),56)
text('FOUR SAFES. ONE WINNER.',(210,0,425),21)
actors.spawn_actor_from_class(u.SafeRaceManager,u.Vector())

tree=u.load_asset('/Game/FAB/Maps/RPGTinyFantasyForest/Mesh/TreePlant/SM_TreeB')
rock=u.load_asset('/Game/FAB/Maps/RPGTinyFantasyForest/Mesh/Rock/SM_RockA')
for i in range(16):
    angle=i*2*math.pi/16
    pos=(math.cos(angle)*1300,math.sin(angle)*1500,-5)
    asset=tree if i%3 else rock
    if asset:
        actor=actors.spawn_actor_from_class(u.StaticMeshActor,u.Vector(*pos),u.Rotator(pitch=0,yaw=i*47,roll=0))
        actor.static_mesh_component.set_static_mesh(asset)
        actor.set_actor_scale3d(u.Vector(1.3,1.3,1.3))
sun=actors.spawn_actor_from_class(u.DirectionalLight,u.Vector(0,0,900),u.Rotator(pitch=-48,yaw=-35,roll=0))
sun.light_component.set_editor_property('intensity',4.0)
sun.light_component.set_editor_property('light_color',u.Color(255,232,201,255))
sky=actors.spawn_actor_from_class(u.SkyLight,u.Vector(0,0,600))
sky.light_component.set_editor_property('real_time_capture',True)
sky.light_component.set_editor_property('intensity',1.1)
actors.spawn_actor_from_class(u.SkyAtmosphere,u.Vector())
for y in (-675,-225,225,675):
    light=actors.spawn_actor_from_class(u.RectLight,u.Vector(-300,y,340),u.Rotator(pitch=-25,yaw=0,roll=0))
    light.light_component.set_editor_property('intensity',1200.0)
    light.light_component.set_editor_property('attenuation_radius',700.0)
    light.light_component.set_editor_property('source_width',180.0)
    light.light_component.set_editor_property('source_height',140.0)
post=actors.spawn_actor_from_class(u.PostProcessVolume,u.Vector())
post.set_editor_property('unbound',True)
settings=post.get_editor_property('settings')
settings.set_editor_property('override_auto_exposure_method',True)
settings.set_editor_property('auto_exposure_method',u.AutoExposureMethod.AEM_MANUAL)
settings.set_editor_property('override_auto_exposure_bias',True)
settings.set_editor_property('auto_exposure_bias',9.0)
post.set_editor_property('settings',settings)
u.get_editor_subsystem(u.UnrealEditorSubsystem).set_level_viewport_camera_info(u.Vector(-1500,-1250,850),u.Rotator(-20,40,0))
level.save_current_level()
u.EditorAssetLibrary.save_directory(ROOT,False,True)
u.log('SAFE_LEVEL_CREATED '+path)
