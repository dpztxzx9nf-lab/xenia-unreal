import math, unreal

def log(m): unreal.log("XBUILD " + str(m))
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
les.new_level('/Game/XeniaTest')
V = unreal.Vector; R = unreal.Rotator

def spawn(cls, loc=V(0,0,0), rot=R(0,0,0)):
    return eas.spawn_actor_from_class(cls, loc, rot)

def smesh(path, loc, scale, movable=False):
    a = spawn(unreal.StaticMeshActor, loc)
    c = a.static_mesh_component
    if movable: c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.EditorAssetLibrary.load_asset(path))
    a.set_actor_scale3d(scale)
    return a

# ground: BasicShapes/Plane is 100x100 uu, 200 m = 20000 uu -> scale 200
ground = smesh('/Engine/BasicShapes/Plane', V(0,0,0), V(200,200,1))
ground.set_actor_label('Ground')

# rig = uniform-scale parent that the sequence drives around the circle
rig = spawn(unreal.TargetPoint, V(2500,0,0)); rig.set_actor_label('Rig')
rig.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)

# capsule stand-in: cylinder 70cm x 70cm x 180cm (no capsule in BasicShapes)
cap = smesh('/Engine/BasicShapes/Cylinder', V(2500,0,90), V(0.7,0.7,1.8), movable=True)
cap.set_actor_label('Character')
cap.attach_to_actor(rig, '', unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)

# third-person camera: 6.5 m behind, 2.2 m up (+ look at char), hfov ~102.6 deg == Three.js vfov 70 @16:9
cam = spawn(unreal.CameraActor, V(2500-650,0,310), R(0,-15,0)); cam.set_actor_label('FollowCam')
cam.attach_to_actor(rig, '', unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)
cc = cam.get_component_by_class(unreal.CameraComponent)
cc.set_editor_property('field_of_view', 102.6)
cc.set_editor_property('aspect_ratio', 1.7778)
cc.set_editor_property('constrain_aspect_ratio', False)
cam.set_editor_property('auto_activate_for_player', unreal.AutoReceiveInput.PLAYER0)

# lighting: directional (shadows) + sky atmosphere + skylight
sun = spawn(unreal.DirectionalLight, V(0,0,1000), R(0,-50,30)); sun.set_actor_label('Sun')
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sc.set_editor_property('cast_shadows', True)
sc.set_editor_property('atmosphere_sun_light', False)
sc.set_editor_property('dynamic_shadow_cascades', 1)
sc.set_editor_property('intensity', 10.0)
# lean: no SkyAtmosphere
sky = spawn(unreal.SkyLight, V(0,0,500))
skc = sky.get_component_by_class(unreal.SkyLightComponent)
skc.set_mobility(unreal.ComponentMobility.MOVABLE)
skc.set_editor_property('real_time_capture', False)

# 60 s circle sequence: r=25 m, 5 m/s -> w = 0.2 rad/s (11.459 deg/s)
seq = unreal.AssetToolsHelpers.get_asset_tools().create_asset('WalkSeq', '/Game', unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
seq.set_display_rate(unreal.FrameRate(60, 1))
total = 61 * 60
seq.set_playback_start(0); seq.set_playback_end(total)
b = seq.add_possessable(rig)
tr = b.add_track(unreal.MovieScene3DTransformTrack)
sec = tr.add_section(); sec.set_range(0, total)
ch = unreal.MovieSceneSectionExtensions.get_all_channels(sec)
log("channels=%d" % len(ch))
LIN = unreal.MovieSceneKeyInterpolation.LINEAR
step = 15
for f in range(0, total + step, step):
    t = f / 60.0
    th = 0.2 * t
    fr = unreal.FrameNumber(f)
    vals = [2500*math.cos(th), 2500*math.sin(th), 0.0, 0.0, 0.0, math.degrees(th) + 90.0, 1.0, 1.0, 1.0]
    for i, v in enumerate(vals):
        ch[i].add_key(fr, v, 0.0, unreal.MovieSceneTimeUnit.DISPLAY_RATE, LIN)
lsa = spawn(unreal.LevelSequenceActor)
lsa.set_sequence_asset(seq) if hasattr(lsa, 'set_sequence_asset') else lsa.set_editor_property('level_sequence_asset', seq)
ps = lsa.get_editor_property('playback_settings')
ps.set_editor_property('auto_play', True)
ps.set_editor_property('loop_count', unreal.MovieSceneSequenceLoopCount(-1))
lsa.set_editor_property('playback_settings', ps)

unreal.EditorAssetLibrary.save_loaded_asset(seq)
les.save_current_level()
unreal.EditorAssetLibrary.save_directory('/Game', only_if_is_dirty=False, recursive=True)
log("DONE actors=%d" % len(eas.get_all_level_actors()))


