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
