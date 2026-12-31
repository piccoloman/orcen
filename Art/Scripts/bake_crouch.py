"""Bake crouch motion from Unreal's Mover examples on the project's shared skeleton.
Run once with the Python script commandlet and -EnablePlugins=MoverExamples.
"""
import unreal as u
dest = "/Game/Characters/Resistance"
tools = u.AssetToolsHelpers.get_asset_tools()
factory = u.AnimSequenceFactory()
factory.target_skeleton = u.load_asset("/Game/Characters/Mannequins/Meshes/SK_Mannequin")
factory.preview_skeletal_mesh = u.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
for name in ("Idle", "Walk_Fwd", "Walk_Left", "Walk_Right", "Walk_Bwd"):
    if u.EditorAssetLibrary.does_asset_exist(dest+'/Crouch_'+name):
        continue
    clip = u.load_asset("/MoverExamples/Characters/Mannequins/Animations/Manny/MM_Unarmed_Crouch_"+name)
    source = clip.data_model_interface
    out = tools.create_asset('Crouch_'+name, dest, u.AnimSequence, factory)
    model = out.data_model_interface
    edit = u.AnimSequencerController()
    edit.set_model(model)
    edit.open_bracket("Bake crouch",False)
    try:
        edit.remove_all_bone_tracks(False)
        edit.set_frame_rate(source.get_frame_rate(),False)
        edit.set_number_of_frames(u.FrameNumber(source.get_number_of_frames()),False)
        poses = [clip.get_anim_pose_at_frame(i, u.AnimPoseEvaluationOptions()) for i in range(source.get_number_of_keys())]
        for bone in source.get_bone_track_names():
            transforms = [pose.get_bone_pose(bone, u.AnimPoseSpaces.LOCAL) for pose in poses]
            tracks = [[t.translation for t in transforms], [t.rotation for t in transforms],
                      [t.scale3d for t in transforms]]
            assert edit.add_bone_curve(bone,False), bone
            assert edit.set_bone_track_keys(bone,*tracks,False), bone
    finally:
        edit.close_bracket(False)
    out.set_editor_property("force_root_lock", True)
    print(out,out.get_play_length(),model.get_num_bone_tracks(),out.get_skeleton())
    assert model.get_num_bone_tracks()==source.get_num_bone_tracks()
    assert u.EditorAssetLibrary.save_loaded_asset(out)
