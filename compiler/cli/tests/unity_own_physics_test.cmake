# A Unity project with Unity's own Rigidbody and colliders and no purr.packages (tests/unity_own_physics/project, as
# Unity saved it): purr adds Box3D, which comes with it, to the build by itself, and what the bake writes of the yard's
# objects (bodies, shapes, parts, scenery with no Transform; the joints of Joints.unity and Chain.prefab) and of the
# project's settings (the tick rate, and gravity as the match starts) compiles with the package as it is, its systems
# in the schedule.
#
#   cmake -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_own_physics_test.cmake

file(REMOVE_RECURSE "${WORK}")
# An installation of the build's purr with Box3D where the packages that come with purr are (src/packages beside its
# bin): a build tree's purr has none. The sanitizer's runtime goes beside it, where Windows' build has one. Box2D too:
# the yard has an object of Unity's 2D physics (Flat), whose package purr adds as well.
get_filename_component(bin "${PURR}" DIRECTORY)
get_filename_component(name "${PURR}" NAME)
file(GLOB beside "${bin}/*.dll")
file(COPY "${PURR}" ${beside} DESTINATION "${WORK}/purr/bin")
file(COPY "${SOURCE}/packages/box3d" "${SOURCE}/packages/box2d" DESTINATION "${WORK}/purr/src/packages")
set(purr "${WORK}/purr/bin/${name}")
file(COPY "${SOURCE}/compiler/cli/tests/unity_own_physics/project/" DESTINATION "${WORK}/project")
file(WRITE "${WORK}/project/Assets/Game.purr" "scene Main { }\n")

execute_process(COMMAND "${purr}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) on a Unity project with no purr.packages:\n${out}${err}")
endif()
if(EXISTS "${WORK}/project/Assets/purr.packages")
    message(FATAL_ERROR "purr wrote a purr.packages in the project's Assets: Box3D is the build's alone")
endif()
foreach(text IN ITEMS "Box3D.StartAtTransform" "Box3D.FollowTransform" "Box3D.Simulate")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have ${text}: Box3D wasn't in the build. It is:\n${out}")
    endif()
endforeach()
# The yard's every collider is carried, Rock's MeshCollider by the mesh the editor exported (the project's
# Library/Purr/meshes), an asset the game's code compiles with: nothing is said of it, nothing is an error, and
# nothing is said of Fixed Timestep, which is Unity's own physics'
foreach(text IN ITEMS "error" "TimeManager.asset" "Rock")
    string(FIND "${err}" "${text}" at)
    if(NOT at EQUAL -1)
        message(FATAL_ERROR "purr said '${text}' of the yard, which has nothing it should say it of:\n${err}")
    endif()
endforeach()

# A game that sets its own tick rate in Purr: the project's settings set none
file(WRITE "${WORK}/project/Assets/Game.purr" "scene Main { }\nsettings\n{\n    tickRate = 20;\n}\n")
execute_process(COMMAND "${purr}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) on a game with a tickRate of its own:\n${out}${err}")
endif()
