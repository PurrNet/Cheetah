# A Unity project with Unity's own Rigidbody2D and 2D colliders and no purr.packages (tests/unity_own_physics2d/project,
# as Unity saved it): purr adds Box2D, which comes with it, to the build by itself, and Box3D not, and what the bake
# writes of the yard's objects and the shapes' (bodies, shapes, polygons cut into pieces, edges, capsules, materials,
# parts, scenery with no Transform) and of the project's settings (Physics 2D's gravity as the match
# starts) compiles with the package as it is, its systems in the schedule.
#
#   cmake -DPURR=<purr> -DSOURCE=<repository> -DWORK=<scratch folder> -P unity_own_physics2d_test.cmake

file(REMOVE_RECURSE "${WORK}")
# An installation of the build's purr with Box2D where the packages that come with purr are (src/packages beside its
# bin): a build tree's purr has none. The sanitizer's runtime goes beside it, where Windows' build has one.
get_filename_component(bin "${PURR}" DIRECTORY)
get_filename_component(name "${PURR}" NAME)
file(GLOB beside "${bin}/*.dll")
file(COPY "${PURR}" ${beside} DESTINATION "${WORK}/purr/bin")
file(COPY "${SOURCE}/packages/box2d" DESTINATION "${WORK}/purr/src/packages")
set(purr "${WORK}/purr/bin/${name}")
# Nothing of the game's own: no .purr file and no lowered C#, the game its scenes alone, which purr bakes with the
# project's settings and the scene the match starts in
file(COPY "${SOURCE}/compiler/cli/tests/unity_own_physics2d/project/" DESTINATION "${WORK}/project")

execute_process(COMMAND "${purr}" schedule Assets --assets Assets WORKING_DIRECTORY "${WORK}/project"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "purr schedule --assets failed (${code}) on a Unity project with no purr.packages:\n${out}${err}")
endif()
if(EXISTS "${WORK}/project/Assets/purr.packages")
    message(FATAL_ERROR "purr wrote a purr.packages in the project's Assets: Box2D is the build's alone")
endif()
foreach(text IN ITEMS "Box2D.StartAtTransform" "Box2D.FollowTransform" "Box2D.Simulate" "Box2D.PartOfTheBodyAbove")
    string(FIND "${out}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "the schedule should have ${text}: Box2D wasn't in the build. It is:\n${out}")
    endif()
endforeach()
string(FIND "${out}" "Box3D." at)
if(NOT at EQUAL -1)
    message(FATAL_ERROR "the schedule has Box3D, which a project of 2D physics alone doesn't need:\n${out}")
endif()
# What the bake can't carry is said of its object; nothing is an error, and nothing is
# said of Fixed Timestep, which is Unity's own physics'
string(FIND "${err}" "Assets/Fixture/Shapes2D.unity: warning: Grouped (\"Grouped\") has a CircleCollider2D that isn't Used By Effector beside a PlatformEffector2D" at)
if(at EQUAL -1)
    message(FATAL_ERROR "purr should have said that Grouped's CircleCollider2D isn't Used By Effector, and said:\n${err}")
endif()
foreach(text IN ITEMS "error" "TimeManager.asset" "Use One Way Grouping")
    string(FIND "${err}" "${text}" at)
    if(NOT at EQUAL -1)
        message(FATAL_ERROR "purr said '${text}' of the yard, which has nothing it should say it of:\n${err}")
    endif()
endforeach()
