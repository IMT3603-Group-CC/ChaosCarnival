"""Run with -ExecutePythonScript in a rendering editor, not a commandlet."""
import unreal as u
from pathlib import Path
import time

level=u.get_editor_subsystem(u.LevelEditorSubsystem)
level.load_level('/Game/Minigames/SafeCracking/L_SafeCracking')
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
editor=u.get_editor_subsystem(u.UnrealEditorSubsystem)
editor.set_level_viewport_camera_info(u.Vector(-480,-675,190),u.Rotator(pitch=-5,yaw=0,roll=0))
frames=0
started=time.monotonic()
def tick(delta):
    global frames
    if time.monotonic()-started<15: return
    frames+=1
    if frames==120:
        u.AutomationLibrary.take_high_res_screenshot(1600,900,str(Path(u.Paths.project_saved_dir())/'SafeCracking'/'safe-preview.png'))
    if frames==180:
        editor.set_level_viewport_camera_info(u.Vector(-1700,-1450,1000),u.Rotator(pitch=-24,yaw=40,roll=0))
    if frames==300:
        u.AutomationLibrary.take_high_res_screenshot(1600,900,str(Path(u.Paths.project_saved_dir())/'SafeCracking'/'level-preview.png'))
    if frames==360:
        u.unregister_slate_post_tick_callback(handle)
        u.SystemLibrary.quit_editor()
handle=u.register_slate_post_tick_callback(tick)
