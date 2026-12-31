# Builds BlockPit's neon still scene (/Game/Neon) and saves a preview picture. Run inside the Unreal editor by preview.sh.
import unreal as u, random, traceback, os
random.seed(7)
ROOT, HERE = '/Game/Neon', os.path.dirname(os.path.abspath(__file__))
EAL, MEL, AT = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.AssetToolsHelpers.get_asset_tools()
C = lambda r, g, b: u.LinearColor(r, g, b, 1)
V = u.Vector
LAYERS = [C(1, .02, .35), C(.45, .05, 1), C(.05, .2, 1), C(0, .75, 1), C(0, 1, .45)]
PIECE = C(1, .33, .02)

def fresh(name, cls, factory):
    p = f'{ROOT}/{name}'
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    return AT.create_asset(name, ROOT, cls, factory)

def material(name, code, out, colour, scalars, setup=None, base=.04, rough=.18):
    m = fresh(name, u.Material, u.MaterialFactoryNew())
    if setup: setup(m)
    ex = lambda cls, y: MEL.create_material_expression(m, cls, -800, y)
    src = {'UV': ex(u.MaterialExpressionTextureCoordinate, 0), 'WP': ex(u.MaterialExpressionWorldPosition, 100),
           'N': ex(u.MaterialExpressionVertexNormalWS, 200), 'CamV': ex(u.MaterialExpressionCameraVectorWS, 300)}
    c = ex(u.MaterialExpressionVectorParameter, 400); c.set_editor_property('parameter_name', 'Color'); c.set_editor_property('default_value', colour)
    src['Color'] = c
    for i, (k, d) in enumerate(scalars.items()):
        s = ex(u.MaterialExpressionScalarParameter, 600+i*100); s.set_editor_property('parameter_name', k); s.set_editor_property('default_value', d); src[k] = s
    cu = MEL.create_material_expression(m, u.MaterialExpressionCustom, -300, 0)
    ins = []
    for k in src:
        i = u.CustomInput(); i.set_editor_property('input_name', k); ins.append(i)
    cu.set_editor_property('inputs', ins); cu.set_editor_property('code', code)
    cu.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    for k, e in src.items():
        if not MEL.connect_material_expressions(e, '', cu, k): raise RuntimeError(f'{name}: input {k}')
    MEL.connect_material_property(cu, '', out)
    if m.get_editor_property('shading_model') != u.MaterialShadingModel.MSM_UNLIT:
        mul = MEL.create_material_expression(m, u.MaterialExpressionMultiply, -300, 400); mul.set_editor_property('const_b', base)
        MEL.connect_material_expressions(c, '', mul, 'A'); MEL.connect_material_property(mul, '', u.MaterialProperty.MP_BASE_COLOR)
        for val, prop, y in ((rough, u.MaterialProperty.MP_ROUGHNESS, 550), (.9, u.MaterialProperty.MP_SPECULAR, 650)):
            k = MEL.create_material_expression(m, u.MaterialExpressionConstant, -300, y); k.set_editor_property('r', val); MEL.connect_material_property(k, '', prop)
    MEL.recompile_material(m); EAL.save_loaded_asset(m)
    return m

def instance(name, parent, colour, **scalars):
    i = fresh(name, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, parent); MEL.set_material_instance_vector_parameter_value(i, 'Color', colour)
    for k, x in scalars.items(): MEL.set_material_instance_scalar_parameter_value(i, k, x)
    EAL.save_loaded_asset(i); return i

BLOCK = '''float2 a = abs(UV - .5) * 2; float e = max(a.x, a.y);
float tube = smoothstep(.70, .77, e) * (1 - smoothstep(.83, .90, e));
float halo = exp(-abs(e - .80) * 9) * .22;
float core = pow(saturate(1 - length(a) * .72), 2) * .16;
float rim = pow(1 - saturate(dot(N, CamV)), 4) * .35;
return (Color * (tube + halo + core + rim) + tube * tube * .035) * Glow;'''
PIT = '''float3 n = abs(N); float3 p = float3(WP.xy + 50, WP.z) / 100;
float3 d = abs(frac(p + .5) - .5); float3 w = max(fwidth(p), .0001);
float3 l = 1 - smoothstep(.010, .010 + w * 1.5, d); float3 h = exp(-d * 16) * .10;
float3 k = (l + h) * step(n, .5); float g = max(k.x, max(k.y, k.z));
float t = saturate(WP.z / 1000); float3 c = lerp(float3(1, .03, .45), Color.rgb, smoothstep(.0, .75, t));
return c * g * Glow * lerp(.55, 1, t);'''
FLAT = 'return Color * Glow;'
GHOST = '''float2 a = abs(UV - .5) * 2; float e = max(a.x, a.y);
return Color * (smoothstep(.86, .93, e) + .07) * Glow;'''

def unlit(m): m.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
def additive(m): unlit(m); m.set_editor_property('blend_mode', u.BlendMode.BLEND_ADDITIVE)

def build():
    EAL.make_directory(ROOT)
    if not EAL.does_asset_exist(f'{ROOT}/SM_Block'):
        t = u.AssetImportTask()
        for k, x in dict(filename=HERE + '/SM_Block.obj', destination_path=ROOT, destination_name='SM_Block', automated=True, save=True, replace_existing=True).items(): t.set_editor_property(k, x)
        AT.import_asset_tasks([t]); u.log(f'BPSCENE imported {list(t.get_editor_property("imported_object_paths"))}')
    block = u.load_asset(f'{ROOT}/SM_Block'); cube = u.load_asset('/Engine/BasicShapes/Cube')
    assert isinstance(block, u.StaticMesh), f'block mesh missing: {block}'
    u.log(f'BPSCENE block size {block.get_bounding_box()}')
    E = u.MaterialProperty.MP_EMISSIVE_COLOR
    mb = material('M_Block', BLOCK, E, LAYERS[0], {'Glow': 3}, base=.10, rough=.16)
    mp = material('M_Pit', PIT, E, C(0, .55, 1), {'Glow': .8}, base=.03, rough=.14)
    ml = material('M_Light', FLAT, E, C(0, .7, 1), {'Glow': 5}, unlit)
    mg = material('M_Ghost', GHOST, E, PIECE, {'Glow': 2.2}, additive)
    layer = [instance(f'MI_Layer{i}', mb, c) for i, c in enumerate(LAYERS)]
    piece = instance('MI_Piece', mb, PIECE, Glow=4.5)
    deck = instance('MI_Deck', mp, C(0, .3, 1), Glow=.10)
    spark = [instance(f'MI_Spark{i}', ml, c, Glow=5) for i, c in enumerate(LAYERS)]

    les = u.get_editor_subsystem(u.LevelEditorSubsystem); eas = u.get_editor_subsystem(u.EditorActorSubsystem)
    lv = f'{ROOT}/L_Neon'
    if EAL.does_asset_exist(lv):
        les.load_level(lv)
        for a in eas.get_all_level_actors(): eas.destroy_actor(a)
    else: les.new_level(lv)

    def mesh(sm, mat, pos, size=1, shadow=True, rot=u.Rotator(0, 0, 0)):
        a = eas.spawn_actor_from_class(u.StaticMeshActor, pos, rot); c = a.static_mesh_component
        c.set_mobility(u.ComponentMobility.MOVABLE); c.set_static_mesh(sm); c.set_material(0, mat); c.set_cast_shadow(shadow)
        a.set_actor_scale3d(size if isinstance(size, V) else V(size, size, size)); return a
    def tag(a, name): a.set_editor_property('tags', [name])      # the game removes 'Demo', and moves 'PieceLamp' and 'Spark'
    cell = lambda x, y, z: V((x-2)*100, (y-2)*100, z*100+50)
    def lamp(pos, colour, power, radius, shadow=False, fog=1.0, spec=0):
        a = eas.spawn_actor_from_class(u.PointLight, pos); c = a.point_light_component
        c.set_mobility(u.ComponentMobility.MOVABLE); c.set_intensity_units(u.LightUnits.UNITLESS); c.set_editor_property('use_inverse_squared_falloff', False)
        c.set_editor_property('light_falloff_exponent', 3); c.set_intensity(power); c.set_light_color(colour, False); c.set_attenuation_radius(radius)
        c.set_cast_shadows(shadow); c.set_volumetric_scattering_intensity(fog); c.set_source_radius(0); c.set_specular_scale(spec); return a

    # The pit: floor, four walls, the deck around the opening, and a light strip along the edge
    mesh(cube, mp, V(0, 0, -10), V(5, 5, .2))
    for s in (-1, 1):
        mesh(cube, mp, V(s*260, 0, 500), V(.2, 5.4, 10)); mesh(cube, mp, V(0, s*260, 500), V(5, .2, 10))
        mesh(cube, deck, V(s*1770, 0, 990), V(30, 60, .2)); mesh(cube, deck, V(0, s*1770, 990), V(5.4, 30, .2))
        mesh(cube, ml, V(s*262, 0, 1003), V(.035, 5.275, .035), False); mesh(cube, ml, V(0, s*262, 1003), V(5.275, .035, .035), False)
    # What has landed: how high each column is, with a few holes so it looks played
    H = [[3, 2, 1, 2, 3], [2, 1, 1, 0, 2], [1, 1, 0, 1, 1], [2, 1, 1, 1, 2], [4, 3, 1, 2, 2]]
    for x in range(5):
        for y in range(5):
            for z in range(H[x][y]): tag(mesh(block, layer[z], cell(x, y, z)), 'Demo')
    # The falling T piece and where it will land
    T = [(1, 3), (2, 3), (3, 3), (2, 2)]; land = max(H[x][y] for x, y in T)
    for x, y in T:
        tag(mesh(block, piece, cell(x, y, 6)), 'Demo'); tag(mesh(block, mg, cell(x, y, land), .98, False), 'Demo')
    tag(lamp(cell(2, 3, 6) + V(0, -30, -75), PIECE, 14, 520, True, 2, .3), 'PieceLamp')
    tag(lamp(cell(2, 3, 6) + V(0, -30, 95), PIECE, 5, 380, False, 1), 'PieceLamp')
    for x, y, i in ((-150, -150, 0), (150, 150, 1), (-150, 150, 2), (150, -150, 3)): lamp(V(x, y, 330), LAYERS[i], 5, 420, False, 1.5)
    for s in (-1, 1):
        lamp(V(s*330, 0, 1080), C(0, .55, 1), 3, 700, False, .3); lamp(V(0, s*330, 1080), C(.5, .05, 1), 3, 700, False, .3)
    for _ in range(90):
        z = random.uniform(150, 1050) ; s = random.uniform(.012, .035)
        tag(mesh(cube, random.choice(spark), V(random.uniform(-235, 235), random.uniform(-235, 235), z), s, False, u.Rotator(*(random.uniform(0, 90) for _ in range(3)))), 'Spark')

    f = eas.spawn_actor_from_class(u.ExponentialHeightFog, V(0, 0, 60)).component
    for k, x in dict(fog_density=.45, fog_height_falloff=2.5, enable_volumetric_fog=True, volumetric_fog_extinction_scale=2.0, volumetric_fog_distance=3000, volumetric_fog_scattering_distribution=.1).items(): f.set_editor_property(k, x)
    f.set_editor_property('fog_inscattering_luminance', C(.004, .001, .01))

    pp = eas.spawn_actor_from_class(u.PostProcessVolume, V(0, 0, 0)); pp.set_editor_property('unbound', True); s = pp.get_editor_property('settings')
    for k, x in dict(auto_exposure_method=u.AutoExposureMethod.AEM_MANUAL, auto_exposure_apply_physical_camera_exposure=False, auto_exposure_bias=0.0,
                     bloom_intensity=.75, bloom_threshold=-1.0, vignette_intensity=.55, scene_fringe_intensity=.6, film_grain_intensity=.0, motion_blur_amount=.0,
                     reflection_method=u.ReflectionMethod.SCREEN_SPACE, screen_space_reflection_intensity=100.0, screen_space_reflection_quality=80.0, screen_space_reflection_max_roughness=.6,
                     ambient_occlusion_intensity=.7, ambient_occlusion_radius=60.0).items():
        s.set_editor_property('override_' + k, True); s.set_editor_property(k, x)
    pp.set_editor_property('settings', s)

    at = V(-190, 0, 1660); cam = eas.spawn_actor_from_class(u.CameraActor, at, u.MathLibrary.find_look_at_rotation(at, V(72, 0, 560)))
    cam.set_editor_property('auto_activate_for_player', u.AutoReceiveInput.PLAYER0)
    cam.camera_component.set_editor_property('field_of_view', 77); cam.camera_component.set_editor_property('constrain_aspect_ratio', False)
    les.save_current_level(); EAL.save_directory(ROOT)
    return cam

state = {'n': 0, 'task': None, 'busy': False}
def finish(): u.unregister_slate_post_tick_callback(state['h']); u.SystemLibrary.quit_editor()
def tick(dt):
    if state['busy']: return            # building and loading make the editor tick again from inside
    state['busy'] = True
    try:
        state['n'] += 1
        if state['n'] == 30: state['cam'] = build(); u.log('BPSCENE built')
        elif state['n'] == 40:
            u.AutomationLibrary.finish_loading_before_screenshot()
            state['task'] = u.AutomationLibrary.take_high_res_screenshot(1920, 1080, 'neon.png', camera=state['cam'], delay=2.0)
            u.log(f'BPSCENE picture asked for, valid task: {state["task"].is_valid_task()}')
        elif state['n'] > 40:
            done = state['task'].is_task_done()
            if done or state['n'] > 3000: u.log(f'BPSCENE picture {"saved" if done else "TIMED OUT"}'); finish()
    except Exception: u.log_error('BPSCENE ' + traceback.format_exc()); finish()
    state['busy'] = False
state['h'] = u.register_slate_post_tick_callback(tick)
