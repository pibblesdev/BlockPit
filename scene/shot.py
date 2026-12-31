# Takes a 4K picture of the finished scene for the PS5 home screen, without changing or saving anything: then copy it next to art.sh and run that.
import unreal as u
u.get_editor_subsystem(u.LevelEditorSubsystem).load_level('/Game/Neon/L_Neon')
cam = [a for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors() if isinstance(a, u.CameraActor)][0]
jobs = ['art-home.png']; st = {'task': None, 'wait': 0, 'n': 0}
def tick(dt):
    try:
        st['wait'] += dt
        if st['n'] == 0 and st['wait'] < 6: return                     # materials and textures settle
        if st['task'] is None or st['task'].is_task_done():
            if jobs:
                name = jobs.pop(0); st['n'] += 1
                st['task'] = u.AutomationLibrary.take_high_res_screenshot(3840, 2160, name, camera=cam, delay=2.0); return
            if st.setdefault('end', st['wait'] + 3) > st['wait']: return
            u.log('BPSCENE pictures done'); u.unregister_slate_post_tick_callback(h); u.SystemLibrary.quit_editor()
    except Exception as e: u.log_error('BPSCENE ' + repr(e)); u.unregister_slate_post_tick_callback(h); u.SystemLibrary.quit_editor()
h = u.register_slate_post_tick_callback(tick)
