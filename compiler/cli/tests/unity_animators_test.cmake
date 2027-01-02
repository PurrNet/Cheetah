# A Unity project with a PurrAnimator and no purr.packages (tests/unity_animators/project): purr adds the Animator
# package, Box3D and Box2D, which come with it, to the build by itself, and what the bake writes (the fighter's Animated
# on its PurrRigidbody's body, the controller and clips the editor exported, the system that sends a clip's event as the
# game's, root motion pushing the body and a PurrRigidbody2D's, and a box, a sphere and a capsule on bones following
# them, grown by a pose's scale, and a Convex MeshCollider's hull following one alone and beside a box; a hitbox its
# clips turn on, a collider's size, its Enabled and its Is Trigger, and fields of the game's) compiles with the packages as
# they are, its systems in the schedule.
#
#   cmake -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_animators_test.cmake

file(REMOVE_RECURSE "${WORK}")
# An installation of the build's purr with the packages where the packages that come with purr are (src/packages
# beside its bin), and the sanitizer's runtime beside it, where Windows' build has one
get_filename_component(bin "${PURR}" DIRECTORY)
get_filename_component(name "${PURR}" NAME)
file(GLOB beside "${bin}/*.dll")
file(COPY "${PURR}" ${beside} DESTINATION "${WORK}/purr/bin")
file(COPY "${SOURCE}/packages/box3d" "${SOURCE}/packages/box2d" DESTINATION "${WORK}/purr/src/packages")
# (the Animator package's own files: its test is a game of its own)
file(GLOB animator "${SOURCE}/packages/animator/*.*")
file(COPY ${animator} DESTINATION "${WORK}/purr/src/packages/animator")
set(purr "${WORK}/purr/bin/${name}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_animators/project/" DESTINATION "${WORK}/project")
file(WRITE "${WORK}/project/Assets/Game.purr" "scene Main { }\n")
# Fighter.fbx's mesh as the editor exports it, written after the model (so not older than it): Box3D's test's unit cube
file(MAKE_DIRECTORY "${WORK}/project/Library/Purr/meshes")
file(COPY_FILE "${SOURCE}/packages/box3d/test/baked/crate.mesh"
    "${WORK}/project/Library/Purr/meshes/a41e0000000000000000000000000002_4300000.mesh")

execute_process(COMMAND "${purr}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) on a Unity project with a PurrAnimator:\n${out}${err}")
endif()
foreach(text IN ITEMS "Animator.Advance" "UnityEngine.Animators.SendClipEvents" "UnityEngine.Animators.SetWhatClipsSet" "Box3D.OwnBoxOnBone"
                      "Animator.PushByRootMotion"
                      "Animator.WalkByRootMotion" "Animator.MoveByRootMotion" "Animator.PushByRootMotion2D"
                      "Animator.FollowBonesSphere" "Animator.FollowBonesBox" "Animator.FollowBonesCapsule"
                      "Animator.FollowBonesHull" "Box3D.Simulate"
                      "Box2D.Simulate")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have ${text}. It is:\n${out}")
    endif()
endforeach()
string(FIND "${err}" "error" at)
if(NOT at EQUAL -1)
    message(FATAL_ERROR "purr said an error of the fighter, which has nothing it should say one of:\n${err}")
endif()

# Where code moves Transforms too, and one dimension's body is on a bone beside bodies of the other: each package has what
# its own bodies need
file(READ "${WORK}/project/Library/Purr/csharp/Game.identities.json" facts)
string(REPLACE "\"version\": 1," "\"version\": 1, \"movesTransforms\": true," facts "${facts}")
file(WRITE "${WORK}/project/Library/Purr/csharp/Game.identities.json" "${facts}")
file(WRITE "${WORK}/project/Assets/Doll.prefab.meta" "fileFormatVersion: 2\nguid: a41e0000000000000000000000000016\n")
foreach(on_bone IN ITEMS 2 3)
    if(on_bone EQUAL 2)
        set(rigidbody 82bcb3f7a75f468da94d804f0c34d8e4) # PurrRigidbody2D
        set(collider_id 61)
        set(collider BoxCollider2D)
        set(other 3)
    else()
        set(rigidbody f8e2000234d74842ac12187a75f5c70d) # PurrRigidbody
        set(collider_id 65)
        set(collider BoxCollider)
        set(other 2)
    endif()
    configure_file("${SOURCE}/compiler/cli/tests/unity_animators/doll.prefab.in" "${WORK}/project/Assets/Doll.prefab" @ONLY)
    execute_process(COMMAND "${purr}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "purr schedule --assets failed (${code}) with a ${on_bone}D body on a bone beside ${other}D physics:\n${out}${err}")
    endif()
    string(FIND "${out}" "Box${on_bone}D.BodyAtBone" bone)
    string(FIND "${out}" "Box${other}D.BodyAtBone" others_bone)
    string(FIND "${out}" "Box${other}D.BodyAtTransform" others_moved)
    if(bone EQUAL -1 OR NOT others_bone EQUAL -1 OR others_moved EQUAL -1)
        message(FATAL_ERROR "with a ${on_bone}D body on a bone, the schedule should have Box${on_bone}D.BodyAtBone alone and Box${other}D.BodyAtTransform. It is:\n${out}")
    endif()
endforeach()
