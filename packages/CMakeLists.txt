# The packages that come with purr:
# games get one by listing it in their purr.packages, and purr compiles it
# with them. Here, each one's tests build it the way purr would.

# A package keeps its systems in their order whatever a game orders its own
# by: `purrc --schedule` on <package>/test/order.purr, with the package as
# purr builds a game that lists it, puts every system in the order
# <package>/test/order.txt lists, a name a line. The order alone is compared,
# and not what purrc says of each wait.
set(PURR_PACKAGE_ORDER "${CMAKE_CURRENT_BINARY_DIR}/expect_order.cmake")

# CPU visibility certificates. The package is ordinary Purr, with no engine
# runtime, renderer, platform or physics dependency.
purr_add_game(purr_cornerculling SOURCES cornerculling/test/game.purr cornerculling/test/example.purr NAME game
    PACKAGES CornerCulling cornerculling/cornerculling.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" cornerculling/test/game_test.c)
target_include_directories(purr_cornerculling PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_cornerculling COMMAND purr_cornerculling)

# Meshes built in code: shapes, merging, welding, normals, tangents, bounds
purr_add_game(purr_geometry SOURCES geometry/test/game.purr NAME game
    PACKAGES Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" geometry/test/game_test.c)
target_include_directories(purr_geometry PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_geometry COMMAND purr_geometry)
# ...and each engine's Mesh names the shapes' parameters in the order the package takes them (signatures.mjs)
if(PURR_NODE)
    add_test(NAME purr_geometry_signatures COMMAND "${PURR_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/geometry/test/signatures.mjs")
endif()
# ...and a chunk of them as Box3D's ground
purr_add_game(purr_geometry_ground SOURCES box3d/bridge.c geometry/test/ground.purr NAME ground
    PACKAGES Box3D box3d/box3d.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" geometry/test/ground_test.c)
target_include_directories(purr_geometry_ground PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_geometry_ground PRIVATE purr_box3d)
add_test(NAME purr_geometry_ground COMMAND purr_geometry_ground)

# An endless world in chunks, each player sent only those near them
purr_add_game(purr_chunks SOURCES chunks/test/game.purr NAME game
    PACKAGES Chunks chunks/chunks.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" chunks/test/game_test.c)
target_include_directories(purr_chunks PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_chunks COMMAND purr_chunks)
# ...in a match over a network: each guest sent only its chunks, saved in the host's store and loaded back
purr_add_game(purr_chunks_session SOURCES chunks/test/session.purr NAME game
    PACKAGES Chunks chunks/chunks.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" chunks/test/session_test.c)
target_include_directories(purr_chunks_session PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_chunks_session COMMAND purr_chunks_session)

# Behavior trees, walked by the game's own system, a leaf at a time
purr_add_game(purr_behaviortrees SOURCES behaviortrees/test/game.purr NAME game
    PACKAGES BehaviorTrees behaviortrees/behaviortrees.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" behaviortrees/test/game_test.c)
target_include_directories(purr_behaviortrees PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_behaviortrees COMMAND purr_behaviortrees)

# State machines: the state is the game's own field; the machine enters, leaves and ticks it at the game's run
purr_add_game(purr_statemachines SOURCES statemachines/test/game.purr NAME game
    PACKAGES StateMachines statemachines/statemachines.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" statemachines/test/game_test.c)
target_include_directories(purr_statemachines PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_statemachines COMMAND purr_statemachines)

# Places under a parent the match doesn't have: the sums Unreal's front end and Godot's both write calls of
purr_add_game(purr_plainparents SOURCES plainparents/test/game.purr NAME game
    PACKAGES PlainParents plainparents/plainparents.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" plainparents/test/game_test.c)
target_include_directories(purr_plainparents PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_plainparents COMMAND purr_plainparents)

# Paths over a walkable surface: nearest points, A* and the funnel, a ray along it
purr_add_game(purr_navigation SOURCES navigation/test/game.purr NAME game
    PACKAGES Navigation navigation/navigation.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/game_test.c)
target_include_directories(purr_navigation PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_navigation COMMAND purr_navigation)
# ...and the same with its search's heap in small functions (navigation/test/calls.purr): what a game's own small
# functions handed lists cost, timed against the same C
purr_add_game(purr_navigation_calls SOURCES navigation/test/game.purr NAME game
    PACKAGES Navigation navigation/test/calls.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/game_test.c)
target_include_directories(purr_navigation_calls PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purr_navigation_calls PRIVATE NAVIGATION_CALLS)
add_test(NAME purr_navigation_calls COMMAND purr_navigation_calls)
# ...and the NavMeshes baked in an engine's editor: a .purrbake's, in a match that asks them
purr_add_game(purr_navigation_baked SOURCES navigation/test/baked.purr navigation/test/levels.purrbake NAME baked
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/baked_test.c)
target_include_directories(purr_navigation_baked PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_navigation_baked COMMAND purr_navigation_baked)
# ...and holes cut in them, where doors shut and crates come to rest
purr_add_game(purr_navigation_cut SOURCES navigation/test/cut.purr navigation/test/levels.purrbake NAME cut
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/cut_test.c)
target_include_directories(purr_navigation_cut PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_navigation_cut COMMAND purr_navigation_cut)
# ...and who walks them by itself, on what was baked, on ground that moves and on what code made
purr_add_game(purr_navigation_agent SOURCES navigation/test/agent.purr navigation/test/levels.purrbake NAME agent
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/agent_test.c)
target_include_directories(purr_navigation_agent PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_navigation_agent COMMAND purr_navigation_agent)
# ...going around each other, with followers and avoiders
purr_add_game(purr_navigation_avoid SOURCES navigation/test/avoid.purr NAME avoid
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/avoid_test.c)
target_include_directories(purr_navigation_avoid PRIVATE "${PROJECT_SOURCE_DIR}/tests")
if(TARGET purr_platform)
    # A crowd on the tick's threads
    target_compile_definitions(purr_navigation_avoid PRIVATE NAVIGATION_TEST_JOBS)
    target_link_libraries(purr_navigation_avoid PRIVATE purr_platform)
endif()
add_test(NAME purr_navigation_avoid COMMAND purr_navigation_avoid)
# (Its crowds are quick, but not under a sanitizer)
set_tests_properties(purr_navigation_avoid PROPERTIES TIMEOUT 300)
# ...and obstacles: holes in the ground that they find their way round, and what they go around by themselves
purr_add_game(purr_navigation_obstacle SOURCES navigation/test/obstacle.purr navigation/test/levels.purrbake navigation/test/rooms.purrbake NAME obstacle
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr navigation/obstacle.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/obstacle_test.c)
target_include_directories(purr_navigation_obstacle PRIVATE "${PROJECT_SOURCE_DIR}/tests")
if(TARGET purr_platform)
    target_compile_definitions(purr_navigation_obstacle PRIVATE NAVIGATION_TEST_JOBS)
    target_link_libraries(purr_navigation_obstacle PRIVATE purr_platform)
endif()
add_test(NAME purr_navigation_obstacle COMMAND purr_navigation_obstacle)
set_tests_properties(purr_navigation_obstacle PROPERTIES TIMEOUT 300)
# ...and links: jumps, ladders, teleporters and docks, from ground to ground
purr_add_game(purr_navigation_link SOURCES navigation/test/link.purr navigation/test/levels.purrbake navigation/test/ledge.purrbake NAME link
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr navigation/obstacle.purr navigation/link.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/link_test.c)
target_include_directories(purr_navigation_link PRIVATE "${PROJECT_SOURCE_DIR}/tests")
if(TARGET purr_platform)
    target_compile_definitions(purr_navigation_link PRIVATE NAVIGATION_TEST_JOBS)
    target_link_libraries(purr_navigation_link PRIVATE purr_platform)
endif()
add_test(NAME purr_navigation_link COMMAND purr_navigation_link)
set_tests_properties(purr_navigation_link PROPERTIES TIMEOUT 300)
# (Its case that starts threads once more by itself, for the thread checker: with all the others it takes that too long)
if(TARGET purr_platform)
    add_test(NAME purr_navigation_link_threads COMMAND purr_navigation_link link_the_same_on_threads)
    set_tests_properties(purr_navigation_link_threads PROPERTIES TIMEOUT 300)
    purr_threads_test(purr_navigation_link_threads purr_navigation_link)
endif()
# ...and links in all the ways that broke them, or might (link_break_test.c)
purr_add_game(purr_navigation_link_break SOURCES navigation/test/link.purr navigation/test/link_more.purr navigation/test/levels.purrbake navigation/test/ledge.purrbake NAME link
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr navigation/obstacle.purr navigation/link.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/link_break_test.c)
target_include_directories(purr_navigation_link_break PRIVATE "${PROJECT_SOURCE_DIR}/tests")
if(TARGET purr_platform)
    target_compile_definitions(purr_navigation_link_break PRIVATE NAVIGATION_TEST_JOBS)
    target_link_libraries(purr_navigation_link_break PRIVATE purr_platform)
endif()
# (By name: link_test.c's own are in there too)
add_test(NAME purr_navigation_link_break COMMAND purr_navigation_link_break break_)
set_tests_properties(purr_navigation_link_break PROPERTIES TIMEOUT 300)
# (Those that play whole games take as long as all the rest, so they run beside them)
add_test(NAME purr_navigation_link_games COMMAND purr_navigation_link_break games_)
set_tests_properties(purr_navigation_link_games PROPERTIES TIMEOUT 300)
foreach(match first second)
    add_test(NAME purr_navigation_link_${match}_match COMMAND purr_navigation_link_break ${match}_match_at_random)
    set_tests_properties(purr_navigation_link_${match}_match PROPERTIES TIMEOUT 300)
    if(TARGET purr_platform)
        purr_threads_test(purr_navigation_link_${match}_match purr_navigation_link_break)
    endif()
endforeach()
# ...and ground that's closed and opened, in a game with nothing else in the way
purr_add_game(purr_navigation_layers SOURCES navigation/test/layers.purr navigation/test/rooms.purrbake NAME layers
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr navigation/obstacle.purr Geometry geometry/geometry.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/layers_test.c)
target_include_directories(purr_navigation_layers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_navigation_layers COMMAND purr_navigation_layers)
# ...in a game with bodies, which are their objects' places
purr_add_game(purr_navigation_agent_bodies SOURCES box3d/bridge.c navigation/test/agent_bodies.purr NAME agent_bodies
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr Geometry geometry/geometry.purr
        Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" navigation/test/agent_bodies_test.c)
target_include_directories(purr_navigation_agent_bodies PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_navigation_agent_bodies PRIVATE purr_box3d)
add_test(NAME purr_navigation_agent_bodies COMMAND purr_navigation_agent_bodies)

# The match's animator: a controller the bake would write, played tick by tick
purr_add_game(purr_animator SOURCES animator/animator_bridge.c animator/test/game.purr NAME game
    PACKAGES Animator animator/animator.purr animator/bones.purr animator/posed.purr animator/root_motion.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/game_test.c)
target_include_directories(purr_animator PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator COMMAND purr_animator)
# ...and the entities on its bones, where code reads them
purr_add_game(purr_animator_posed SOURCES animator/animator_bridge.c animator/test/posed.purr NAME posed
    PACKAGES Animator animator/animator.purr animator/bones.purr animator/posed.purr animator/root_motion.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/posed_test.c)
target_include_directories(purr_animator_posed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_posed COMMAND purr_animator_posed)
# ...and what a frame between two ticks shows
purr_add_game(purr_animator_between SOURCES animator/animator_bridge.c animator/test/between.purr NAME between
    PACKAGES Animator animator/animator.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/between_test.c)
target_include_directories(purr_animator_between PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_between COMMAND purr_animator_between)
# ...and the states that code plays and fades into, tick by tick
purr_add_game(purr_animator_plays SOURCES animator/animator_bridge.c animator/test/plays.purr NAME plays
    PACKAGES Animator animator/animator.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/plays_test.c)
target_include_directories(purr_animator_plays PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_plays COMMAND purr_animator_plays)
# ...and machines in states, beside Unreal's own rules written again
purr_add_game(purr_animator_nested SOURCES animator/animator_bridge.c animator/test/nested.purr NAME nested
    PACKAGES Animator animator/animator.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/nested_test.c)
target_include_directories(purr_animator_nested PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_nested COMMAND purr_animator_nested)
# ...and how many blends are kept of those
purr_add_game(purr_animator_chains SOURCES animator/animator_bridge.c animator/test/chains.purr NAME chains
    PACKAGES Animator animator/animator.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/chains_test.c)
target_include_directories(purr_animator_chains PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_chains COMMAND purr_animator_chains)
# ...and what stays of the looks a state changed, where a controller has one that leaves them be
purr_add_game(purr_animator_looks SOURCES animator/animator_bridge.c animator/test/looks.purr NAME looks
    PACKAGES Animator animator/animator.purr animator/looks.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/looks_test.c)
target_include_directories(purr_animator_looks PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_looks COMMAND purr_animator_looks)
# ...and blends whose animations go on each by itself, as Godot's do
purr_add_game(purr_animator_blend_times SOURCES animator/animator_bridge.c animator/test/blend_times.purr NAME blend_times
    PACKAGES Animator animator/animator.purr animator/blend_times.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/blend_times_test.c)
target_include_directories(purr_animator_blend_times PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_blend_times COMMAND purr_animator_blend_times)
# ...and what clips set of the match beside bones
purr_add_game(purr_animator_curves SOURCES animator/animator_bridge.c animator/test/curves.purr NAME curves
    PACKAGES Animator animator/animator.purr animator/looks.purr animator/curves.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/curves_test.c)
target_include_directories(purr_animator_curves PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_curves COMMAND purr_animator_curves)
# ...and those code asks for by name, with the events of a clip that go on, as Unreal's do
purr_add_game(purr_animator_curve_values SOURCES animator/animator_bridge.c animator/test/curve_values.purr NAME curve_values
    PACKAGES Animator animator/animator.purr animator/curves.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/curve_values_test.c)
target_include_directories(purr_animator_curve_values PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_animator_curve_values COMMAND purr_animator_curve_values)

file(WRITE "${PURR_PACKAGE_ORDER}" [=[
execute_process(
    COMMAND "${PURRC}" "${GAME}" --package "${PACKAGE}" "${SOURCE}" --schedule
    RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "purrc --schedule failed:\n${stderr}")
endif()
string(REPLACE "\r\n" "\n" stdout "${stdout}")
string(REGEX MATCHALL "(^|\n)stage +[0-9]+ +[^ \n]+" lines "${stdout}")
set(order "")
foreach(line IN LISTS lines)
    string(REGEX REPLACE "^\n?stage +[0-9]+ +" "" name "${line}")
    string(APPEND order "${name}\n")
endforeach()
file(READ "${EXPECTED}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
if(NOT order STREQUAL expected)
    message(FATAL_ERROR "the order of the systems changed. Expected (${EXPECTED}):\n${expected}\nGot:\n${order}")
endif()
]=])

function(purr_package_order_test name namespace source folder)
    add_test(NAME ${name}
        COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DGAME=${folder}/order.purr" "-DPACKAGE=${namespace}"
            "-DSOURCE=${source}" "-DEXPECTED=${folder}/order.txt" -P "${PURR_PACKAGE_ORDER}")
    # The game is nothing's to build, so purr_add_game doesn't list it: for editors, it's a game of these two
    # files (see purr_write_games_manifest in cmake/Purr.cmake)
    set_property(GLOBAL APPEND PROPERTY PURR_GAME_LINES "${name}\t${folder}/order.purr" "${name}\t${source}\t${namespace}")
endfunction()

# Box2D's own sources, as they came: a library the tests share, with its
# warnings off. The package's bridge is ours, and compiles with each test.
file(GLOB box2d_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/box2d/box2d/src/*.c")
add_library(purr_box2d STATIC ${box2d_sources})
# With the flags a game's C gets, which keep float math the same everywhere:
# without them, clang fuses a multiply and an add on ARM, and Box2D steps
# otherwise there
target_link_libraries(purr_box2d PRIVATE purr_flags)
# The tests' own games end at an assertion of its that fails, where a game says it and goes on (numbers.inc)
target_compile_definitions(purr_box2d INTERFACE PURR_PHYSICS_FAULTS_STOP)
target_compile_options(purr_box2d PRIVATE -w)
# Optimized in debug builds too: their steps are most of what the physics tests take. Results are the
# same either way (the pins agree in debug and release). Asserts stay on.
target_compile_options(purr_box2d PRIVATE $<$<CONFIG:Debug>:-O2>)
if(PURR_SANITIZE)
    # As it came, it hands memset no array where it has none to clear (0
    # bytes of it), which the sanitizer would stop on: that check is off for
    # its sources, like its warnings. The rest stays on.
    target_compile_options(purr_box2d PRIVATE -fno-sanitize=nonnull-attribute)
endif()

# Each of its games is built with the package as purr builds one that lists it,
# the package's file before the game's own: a package's systems that a game has
# no entities for (parts, in a game with none) say nothing, where a game's own
# would be warned about.
purr_add_game(purr_box2d_stack SOURCES box2d/bridge.c box2d/test/stack.purr NAME game PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/stack_test.c)
target_include_directories(purr_box2d_stack PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_stack PRIVATE purr_box2d)
if(TARGET purr_platform)
    # Its steps on the tick's threads
    target_compile_definitions(purr_box2d_stack PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_stack PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_stack COMMAND purr_box2d_stack)
set_tests_properties(purr_box2d_stack PROPERTIES TIMEOUT 120)

# Bullets swept against each other (box2d/test/bullets_test.c), on Box2D alone
add_executable(purr_box2d_bullets "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/bullets_test.c)
target_include_directories(purr_box2d_bullets PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(purr_box2d_bullets SYSTEM PRIVATE box2d/box2d/src)
target_link_libraries(purr_box2d_bullets PRIVATE purr purr_box2d)
if(NOT PURR_WEB)
    target_compile_definitions(purr_box2d_bullets PRIVATE BULLETS_THREADS)
endif()
add_test(NAME purr_box2d_bullets COMMAND purr_box2d_bullets)
set_tests_properties(purr_box2d_bullets PROPERTIES TIMEOUT 120)

# What a joint that can break costs a tick (Box2D.Breakable, BreakJoints): breaks.purr's pendulums with and without
purr_add_game(purr_box2d_breaks SOURCES box2d/bridge.c box2d/test/breaks.purr NAME game PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/breaks_test.c)
target_include_directories(purr_box2d_breaks PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_breaks PRIVATE purr_box2d)
add_test(NAME purr_box2d_breaks COMMAND purr_box2d_breaks)
set_tests_properties(purr_box2d_breaks PROPERTIES TIMEOUT 120)

# What a level of 1,000 tiles costs a tick as separate tiles and merged by a CompositeCollider2D into Polygons or
# Outlines, with 300 crates falling onto it and at rest (box2d/test/tilemaps.purr)
purr_add_game(purr_box2d_tilemaps SOURCES box2d/bridge.c box2d/test/tilemaps.purr NAME game PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/tilemaps_test.c)
target_include_directories(purr_box2d_tilemaps PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_tilemaps PRIVATE purr_box2d)
add_test(NAME purr_box2d_tilemaps COMMAND purr_box2d_tilemaps)
set_tests_properties(purr_box2d_tilemaps PROPERTIES TIMEOUT 120)

# A Godot 2D level as the Godot addon lowers it, in pixels (UseLengthUnits): its crates' fall, its pinned hash, and
# what a tick costs as a merged TileMapLayer, a box a tile and a StaticBody2D a tile (box2d/test/godot2d.purr)
purr_add_game(purr_box2d_godot2d SOURCES box2d/bridge.c box2d/test/godot2d.purr NAME game PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/godot2d_test.c)
target_include_directories(purr_box2d_godot2d PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_godot2d PRIVATE purr_box2d)
add_test(NAME purr_box2d_godot2d COMMAND purr_box2d_godot2d)
set_tests_properties(purr_box2d_godot2d PROPERTIES TIMEOUT 120)

purr_package_order_test(purr_box2d_order Box2D "${CMAKE_CURRENT_SOURCE_DIR}/box2d/box2d.purr" "${CMAKE_CURRENT_SOURCE_DIR}/box2d/test")

purr_add_game(purr_box2d_complete SOURCES box2d/bridge.c box2d/test/complete.purr NAME complete PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/complete_test.c)
target_include_directories(purr_box2d_complete PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_complete PRIVATE purr_box2d)
add_test(NAME purr_box2d_complete COMMAND purr_box2d_complete)
set_tests_properties(purr_box2d_complete PROPERTIES TIMEOUT 120)

# What code leaves in a body, a target, a shape or the world's settings, a number that isn't one, doesn't end the program
purr_add_game(purr_box2d_numbers SOURCES box2d/bridge.c box2d/test/numbers.purr NAME numbers PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/numbers_test.c)
target_include_directories(purr_box2d_numbers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_numbers PRIVATE purr_box2d)
add_test(NAME purr_box2d_numbers COMMAND purr_box2d_numbers)
set_tests_properties(purr_box2d_numbers PROPERTIES TIMEOUT 120)

# What Box2D can't make, a shape or a joint, is said once with its entity's name; limits given the other way around are held
purr_add_game(purr_box2d_refused SOURCES box2d/bridge.c box2d/test/refused.purr NAME refused PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/refused_test.c)
target_include_directories(purr_box2d_refused PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_refused PRIVATE purr_box2d)
add_test(NAME purr_box2d_refused COMMAND purr_box2d_refused)
set_tests_properties(purr_box2d_refused PROPERTIES TIMEOUT 120)

# Shapes sized again at the scale their entity is spawned at (MadeAt)
purr_add_game(purr_box2d_scaled SOURCES box2d/bridge.c box2d/test/scaled.purr NAME scaled PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/scaled_test.c)
target_include_directories(purr_box2d_scaled PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_scaled PRIVATE purr_box2d)
add_test(NAME purr_box2d_scaled COMMAND purr_box2d_scaled)
set_tests_properties(purr_box2d_scaled PROPERTIES TIMEOUT 120)

# ...and as it changes in the match (FollowsScale)
purr_add_game(purr_box2d_resized SOURCES box2d/bridge.c box2d/test/resized.purr NAME resized PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/resized_test.c)
target_include_directories(purr_box2d_resized PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_resized PRIVATE purr_box2d)
add_test(NAME purr_box2d_resized COMMAND purr_box2d_resized)
set_tests_properties(purr_box2d_resized PROPERTIES TIMEOUT 120)

purr_add_game(purr_box2d_towing SOURCES box2d/bridge.c box2d/test/towing.purr NAME towing PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/towing_test.c)
target_include_directories(purr_box2d_towing PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_towing PRIVATE purr_box2d)
add_test(NAME purr_box2d_towing COMMAND purr_box2d_towing)
set_tests_properties(purr_box2d_towing PROPERTIES TIMEOUT 120)

# What a game does with it: systems ordered against the step, views, impulses,
# bodies at rest that code moves, and sensors. A game that's built with the
# package as purr builds one that lists it, the package's files before its own.
purr_add_game(purr_box2d_course SOURCES box2d/bridge.c box2d/test/course.purr NAME course PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/course_test.c)
target_include_directories(purr_box2d_course PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_course PRIVATE purr_box2d)
add_test(NAME purr_box2d_course COMMAND purr_box2d_course)
set_tests_properties(purr_box2d_course PROPERTIES TIMEOUT 120)

# Its image written as what changed of the last one, against the image written
# whole: a match of its own, so that the one above keeps its pinned hashes, and
# Box2D by itself.
purr_add_game(purr_box2d_parts SOURCES box2d/bridge.c box2d/test/yard.purr NAME yard PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/parts_test.c)
target_include_directories(purr_box2d_parts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_parts PRIVATE purr_box2d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box2d_parts PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_parts PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_parts COMMAND purr_box2d_parts)
set_tests_properties(purr_box2d_parts PROPERTIES TIMEOUT 300)

# What a body is made of and what code asks of the world: parts, bodies that
# change what they are, rays, shapes cast and looked into, what's in a sensor,
# hits, and how the world is tuned.
purr_add_game(purr_box2d_kit SOURCES box2d/bridge.c box2d/test/kit.purr NAME kit PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/kit_test.c)
target_include_directories(purr_box2d_kit PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_kit PRIVATE purr_box2d)
if(TARGET purr_platform)
    # What a system asks on the tick's threads
    target_compile_definitions(purr_box2d_kit PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_kit PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_kit COMMAND purr_box2d_kit)
# 300, as purr_box2d_parts: under the thread sanitizer it took 115 to 118 s three times running (the suites' runner,
# 2026-12-06), which 120 lets by only on a machine doing nothing else
set_tests_properties(purr_box2d_kit PROPERTIES TIMEOUT 300)

# Bodies that code puts to sleep and wakes, and what `asleep` reads of them: a
# scene of its own, through what a match does to a world.
purr_add_game(purr_box2d_sleep SOURCES box2d/bridge.c box2d/test/sleep.purr NAME sleeping PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/sleep_test.c)
target_include_directories(purr_box2d_sleep PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_sleep PRIVATE purr_box2d)
add_test(NAME purr_box2d_sleep COMMAND purr_box2d_sleep)
set_tests_properties(purr_box2d_sleep PROPERTIES TIMEOUT 120)

# The single-hit queries and overlaps that meet sensors where they're asked to,
# as Unity's 2D queries meet triggers, and a point's overlap
purr_add_game(purr_box2d_sensors SOURCES box2d/bridge.c box2d/test/sensors.purr NAME sensing PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/sensors_test.c)
target_include_directories(purr_box2d_sensors PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_sensors PRIVATE purr_box2d)
add_test(NAME purr_box2d_sensors COMMAND purr_box2d_sensors)

# What the package says of bodies that touch: whether a touch was a sensor's,
# and the points where two bodies touch, for Unity's 2D collision and trigger
# messages
purr_add_game(purr_box2d_touching SOURCES box2d/bridge.c box2d/test/touching.purr NAME touching PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/touching_test.c)
target_include_directories(purr_box2d_touching PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_touching PRIVATE purr_box2d)
add_test(NAME purr_box2d_touching COMMAND purr_box2d_touching)

# What touches a collider or a body, a trigger's from both sides, by category (Physics.Touches; Unity's IsTouching,
# IsTouchingLayers and GetContacts of colliders)
purr_add_game(purr_box2d_touches SOURCES box2d/bridge.c box2d/test/touches.purr NAME touches PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/touches_test.c)
target_include_directories(purr_box2d_touches PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_touches PRIVATE purr_box2d)
add_test(NAME purr_box2d_touches COMMAND purr_box2d_touches)

# The same question asked by each of 1,200 crates before the step: on one thread, and with the crates shared out on
# the tick's threads, each question taking the bridge's turn to find its world
purr_add_game(purr_box2d_touches_threads SOURCES box2d/bridge.c box2d/test/touches_threads.purr NAME touchesthreads
    PACKAGES Box2D box2d/box2d.purr HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/touches_threads_test.c)
target_include_directories(purr_box2d_touches_threads PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_touches_threads PRIVATE purr_box2d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box2d_touches_threads PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_touches_threads PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_touches_threads COMMAND purr_box2d_touches_threads)
set_tests_properties(purr_box2d_touches_threads PROPERTIES TIMEOUT 120)

# Points and distances (Physics.Contains, ClosestPoint and Distance; Unity's OverlapPoint, ClosestPoint and Distance of
# colliders and bodies): with no skin, and with Unity's on polygons, as Unity's own answered of the same colliders
purr_add_game(purr_box2d_points SOURCES box2d/bridge.c box2d/test/points.purr NAME points PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/points_test.c)
target_include_directories(purr_box2d_points PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_points PRIVATE purr_box2d)
add_test(NAME purr_box2d_points COMMAND purr_box2d_points)

# The centre of a box is in the box, wherever its body flies (box2d/test/box_centre_test.c)
purr_add_game(purr_box2d_box_centre SOURCES box2d/bridge.c box2d/test/box_centre.purr NAME box_centre PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/box_centre_test.c)
target_include_directories(purr_box2d_box_centre PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_box_centre PRIVATE purr_box2d)
add_test(NAME purr_box2d_box_centre COMMAND purr_box2d_box_centre)

# ...of round shapes about one point, which have no one shortest way out, and of a body where code put it
purr_add_game(purr_box2d_centered SOURCES box2d/bridge.c box2d/test/centered.purr NAME centered PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/centered_test.c)
target_include_directories(purr_box2d_centered PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_centered PRIVATE purr_box2d)
add_test(NAME purr_box2d_centered COMMAND purr_box2d_centered)

# A body and a collider skip a disabled shape (box2d/test/shape_disabled_test.c)
purr_add_game(purr_box2d_shape_disabled SOURCES box2d/bridge.c box2d/test/shape_disabled.purr NAME shape_disabled PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/shape_disabled_test.c)
target_include_directories(purr_box2d_shape_disabled PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_shape_disabled PRIVATE purr_box2d)
add_test(NAME purr_box2d_shape_disabled COMMAND purr_box2d_shape_disabled)

# A collider's and a body's casts and a collider's ray (Physics.CastAll and RaycastAll of an entity and a body; Unity's
# Collider2D.Cast and Raycast, Rigidbody2D.Cast): as Unity's own answered of the same colliders
purr_add_game(purr_box2d_casts SOURCES box2d/bridge.c box2d/test/casts.purr NAME casts PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/casts_test.c)
target_include_directories(purr_box2d_casts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_casts PRIVATE purr_box2d)
add_test(NAME purr_box2d_casts COMMAND purr_box2d_casts)

# A shape cast's point (Physics.Cast and CastAll of a box, a circle and a capsule from a place; Unity's Physics2D.BoxCast,
# CircleCast and CapsuleCast): the middle of where the two meet, as Unity's own answered of the same colliders
purr_add_game(purr_box2d_shape_casts SOURCES box2d/bridge.c box2d/test/shape_casts.purr NAME shapecasts PACKAGES Box2D
    box2d/box2d.purr HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/shape_casts_test.c)
target_include_directories(purr_box2d_shape_casts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_shape_casts PRIVATE purr_box2d)
add_test(NAME purr_box2d_shape_casts COMMAND purr_box2d_shape_casts)

# Casts and sweeps from where a body rests: along a floor made of boxes they meet the wall on it, neither the floor nor
# its next box, as Unity's and Godot's do
purr_add_game(purr_box2d_resting SOURCES box2d/bridge.c box2d/test/resting.purr NAME resting PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/resting_test.c)
target_include_directories(purr_box2d_resting PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_resting PRIVATE purr_box2d)
add_test(NAME purr_box2d_resting COMMAND purr_box2d_resting)

# One-way platforms (OneWay, Unity's PlatformEffector2D): through from below, held off while a touch lasts, solid from
# above, sides with no friction, through a world made again from the match's image
purr_add_game(purr_box2d_one_way SOURCES box2d/bridge.c box2d/test/one_way.purr NAME oneway PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/one_way_test.c)
target_include_directories(purr_box2d_one_way PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_one_way PRIVATE purr_box2d)
if(TARGET purr_platform)
    # Its steps shared out on the tick's threads
    target_compile_definitions(purr_box2d_one_way PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_one_way PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_one_way COMMAND purr_box2d_one_way)
# ...turned under a crate asleep on it, which falls through (box2d/test/one_way_turned.purr)
purr_add_game(purr_box2d_one_way_turned SOURCES box2d/bridge.c box2d/test/one_way_turned.purr NAME oneway_turned PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/one_way_turned_test.c)
target_include_directories(purr_box2d_one_way_turned PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_one_way_turned PRIVATE purr_box2d)
add_test(NAME purr_box2d_one_way_turned COMMAND purr_box2d_one_way_turned)
# ...that let a body through as one (OneWay.group, Unity's Use One Way Grouping; box2d/test/one_way_grouped.purr)
purr_add_game(purr_box2d_one_way_grouped SOURCES box2d/bridge.c box2d/test/one_way_grouped.purr NAME grouped PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/one_way_grouped_test.c)
target_include_directories(purr_box2d_one_way_grouped PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_one_way_grouped PRIVATE purr_box2d)
add_test(NAME purr_box2d_one_way_grouped COMMAND purr_box2d_one_way_grouped)
# ...with a shape made again of other fields while it's let through, or while it stands there (box2d/test/one_way_resized.purr)
purr_add_game(purr_box2d_one_way_resized SOURCES box2d/bridge.c box2d/test/one_way_resized.purr NAME one_way_resized
    PACKAGES Box2D box2d/box2d.purr HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/one_way_resized_test.c)
target_include_directories(purr_box2d_one_way_resized PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_one_way_resized PRIVATE purr_box2d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box2d_one_way_resized PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_one_way_resized PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_one_way_resized COMMAND purr_box2d_one_way_resized)
# ...passed by rays and casts that ask to, as the bodies are let through (QueryFilter.oneWay; box2d/test/one_way_casts.purr)
purr_add_game(purr_box2d_one_way_casts SOURCES box2d/bridge.c box2d/test/one_way_casts.purr NAME oneway_casts PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/one_way_casts_test.c)
target_include_directories(purr_box2d_one_way_casts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_one_way_casts PRIVATE purr_box2d)
add_test(NAME purr_box2d_one_way_casts COMMAND purr_box2d_one_way_casts)
# ...turned by a player's input in a match: the other client guesses it unturned, runs the ticks again with the turn,
# and every confirmed tick is the server's (box2d/test/one_way_rollback.purr)
purr_add_game(purr_box2d_one_way_rollback SOURCES box2d/bridge.c box2d/test/one_way_rollback.purr NAME oneway_rollback
    PACKAGES Box2D box2d/box2d.purr HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/one_way_rollback_test.c)
target_include_directories(purr_box2d_one_way_rollback PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_one_way_rollback PRIVATE purr_box2d)
add_test(NAME purr_box2d_one_way_rollback COMMAND purr_box2d_one_way_rollback)
set_tests_properties(purr_box2d_one_way_rollback PROPERTIES TIMEOUT 120)

# Characters that code runs along the ground: slopes, walls, loops, jumps (CharacterController; box2d/test/characters2d.purr)
purr_add_game(purr_box2d_characters SOURCES box2d/bridge.c box2d/test/characters2d.purr NAME characters2d PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/characters2d_test.c)
target_include_directories(purr_box2d_characters PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_characters PRIVATE purr_box2d)
add_test(NAME purr_box2d_characters COMMAND purr_box2d_characters)
set_tests_properties(purr_box2d_characters PROPERTIES TIMEOUT 120)

# Bodies out of the world while their entity has Off (Unity's object turned off): out and moved by nothing, found by
# no query, parted, saying no speed, a Target sent them spent where they are; back where their component says, awake
# and still, touching again; and a match set back to a snapshot with a body out the same tick by tick
purr_add_game(purr_box2d_off SOURCES box2d/bridge.c box2d/test/off.purr NAME offs PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/off_test.c)
target_include_directories(purr_box2d_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_off PRIVATE purr_box2d)
if(TARGET purr_platform)
    # Its bodies going out and back beside steps shared out on the tick's threads
    target_compile_definitions(purr_box2d_off PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_off PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_off COMMAND purr_box2d_off)

# A body's locks and its `paused` (Unity's Freeze Position X and Y, and its Rigidbody2D's `simulated` false): locked
# along an axis it goes nowhere along it; paused it's out of the world as an entity's that's off is, keeping its speeds,
# and back at them; an entity on again doesn't bring a paused body back; and a match set back to a snapshot with a body
# paused the same tick by tick
purr_add_game(purr_box2d_pause SOURCES box2d/bridge.c box2d/test/pause.purr NAME pauses PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/pause_test.c)
target_include_directories(purr_box2d_pause PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_pause PRIVATE purr_box2d)
add_test(NAME purr_box2d_pause COMMAND purr_box2d_pause)

# Pairs of entities whose shapes never meet (IgnorePairs, Unity's Physics2D.IgnoreCollision): a box on the floor whose
# pair with it is ignored falls through, one no longer ignored while it's in the floor is pushed out, one asleep is
# woken, a shape made anew goes on being ignored, a sensor never sees an ignored body, a destroyed entity's pair goes,
# and a match set back to a snapshot the same tick by tick
purr_add_game(purr_box2d_ignore SOURCES box2d/bridge.c box2d/test/ignore.purr NAME ignoring PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/ignore_test.c)
target_include_directories(purr_box2d_ignore PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_ignore PRIVATE purr_box2d)
add_test(NAME purr_box2d_ignore COMMAND purr_box2d_ignore)
# ...a part's pair, whose shapes are found as a body's are, and a pair with none, which IgnorePairs drops: a game of
# its own, as ignore.purr's hashes are pinned
purr_add_game(purr_box2d_ignore_parts SOURCES box2d/bridge.c box2d/test/ignore_parts.purr NAME ignoring_parts PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/ignore_parts_test.c)
target_include_directories(purr_box2d_ignore_parts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_ignore_parts PRIVATE purr_box2d)
add_test(NAME purr_box2d_ignore_parts COMMAND purr_box2d_ignore_parts)
# What OverlapParts gives: the entity of each shape met, a part's for a part's shape, as Unity's Physics2D overlaps
# give the child collider (the C# front end's Overlap helpers ask it)
purr_add_game(purr_box2d_overlap_parts SOURCES box2d/bridge.c box2d/test/overlap_parts.purr NAME overlapping_parts PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/overlap_parts_test.c)
target_include_directories(purr_box2d_overlap_parts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_overlap_parts PRIVATE purr_box2d)
add_test(NAME purr_box2d_overlap_parts COMMAND purr_box2d_overlap_parts)
# A collider a host made several shapes of (PieceOf), as Unity's PolygonCollider2D that isn't convex is baked: every query
# gives it once and by one entity, now and rewound, and what's asked of it is asked of each of its pieces
purr_add_game(purr_box2d_pieces SOURCES box2d/bridge.c box2d/test/pieces.purr NAME pieces PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/pieces_test.c)
target_include_directories(purr_box2d_pieces PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_pieces PRIVATE purr_box2d)
add_test(NAME purr_box2d_pieces COMMAND purr_box2d_pieces)

# ...and what one touches: once for each other collider, from the first of its pieces that touches it to the last. A
# ball that crosses it, a piece or the whole of it destroyed, turned off, ignored or made a sensor while two are touched,
# a sensor and a chain of several, how fast one is met, a match set back to a snapshot; and of two bodies where a host asks so
purr_add_game(purr_box2d_whole_touches SOURCES box2d/bridge.c box2d/test/whole_touches.purr NAME whole_touches PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/whole_touches_test.c)
target_include_directories(purr_box2d_whole_touches PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_whole_touches PRIVATE purr_box2d)
add_test(NAME purr_box2d_whole_touches COMMAND purr_box2d_whole_touches)

# The game's own layer matrix (UseLayerMatrix, Unity's Physics2D.IgnoreLayerCollision as a game runs): a box on the
# floor whose layer and the floor's are set apart falls through, one set back while it's in the floor is pushed out, one
# asleep is woken, one whose pair of layers never changes keeps its touch, a shape made anew stays apart, a sensor never
# sees a body on a layer apart, a layer apart from itself, and a match set back to a snapshot the same tick by tick
purr_add_game(purr_box2d_layers SOURCES box2d/bridge.c box2d/test/layers.purr NAME layers PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/layers_test.c)
target_include_directories(purr_box2d_layers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_layers PRIVATE purr_box2d)
add_test(NAME purr_box2d_layers COMMAND purr_box2d_layers)

# A body's own weight (Weight and Weigh, Unity's Rigidbody2D.mass and inertia, as Unity's 2D has them): a box set to
# weigh 4 pushed and turned as one of 4, one of a set inertia turned by it, a mass or an inertia that's no number above 0
# the shapes', a mass and an inertia that outlive a part coming and going and a box growing, a kinematic body's and a
# locked one's kept for when they turn, a body of no shape falling, Box2D given a weight only where it changed, and a
# match set back to a snapshot, rolled back and joined the same tick by tick
purr_add_game(purr_box2d_weights SOURCES box2d/bridge.c box2d/test/weights.purr NAME weights PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/weights_test.c)
target_include_directories(purr_box2d_weights PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_weights PRIVATE purr_box2d)
add_test(NAME purr_box2d_weights COMMAND purr_box2d_weights)

# A collider turned off, or made a sensor, from code weighs nothing in its body (box2d/test/switched_test.c)
purr_add_game(purr_box2d_switched SOURCES box2d/bridge.c box2d/test/switched.purr NAME switched PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/switched_test.c)
target_include_directories(purr_box2d_switched PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_switched PRIVATE purr_box2d)
add_test(NAME purr_box2d_switched COMMAND purr_box2d_switched)

# A push given in the tick that changes what a body is, or puts it back in the world (box2d/test/pushes_test.c)
purr_add_game(purr_box2d_pushes SOURCES box2d/bridge.c box2d/test/pushes.purr NAME pushes PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/pushes_test.c)
target_include_directories(purr_box2d_pushes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_pushes PRIVATE purr_box2d)
add_test(NAME purr_box2d_pushes COMMAND purr_box2d_pushes)

# A car moved to another place without its wheels, on each kind of joint (box2d/test/stretched_test.c)
purr_add_game(purr_box2d_stretched SOURCES box2d/bridge.c box2d/test/stretched.purr NAME stretched PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/stretched_test.c)
target_include_directories(purr_box2d_stretched PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_stretched PRIVATE purr_box2d)
add_test(NAME purr_box2d_stretched COMMAND purr_box2d_stretched)

# What a ball that hits the ground hard spins at (box2d/test/spin_test.c)
purr_add_game(purr_box2d_spin SOURCES box2d/bridge.c box2d/test/spin.purr NAME spin PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/spin_test.c)
target_include_directories(purr_box2d_spin PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_spin PRIVATE purr_box2d)
add_test(NAME purr_box2d_spin COMMAND purr_box2d_spin)

# ...and how fast one may that the game or the engine's project says a limit for (box2d/test/spin_limits_test.c)
purr_add_game(purr_box2d_spin_limits SOURCES box2d/bridge.c box2d/test/spin_limits.purr NAME spin_limits PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/spin_limits_test.c)
target_include_directories(purr_box2d_spin_limits PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_spin_limits PRIVATE purr_box2d)
add_test(NAME purr_box2d_spin_limits COMMAND purr_box2d_spin_limits)

# Bodies whose surface goes while they stay where they are (box2d/test/belts_test.c)
purr_add_game(purr_box2d_belts SOURCES box2d/bridge.c box2d/test/belts.purr NAME belts PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/belts_test.c)
target_include_directories(purr_box2d_belts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_belts PRIVATE purr_box2d)
add_test(NAME purr_box2d_belts COMMAND purr_box2d_belts)

# How the friction and the bounce of two shapes become one, where they say how (box2d/test/mixing_test.c)
purr_add_game(purr_box2d_mixing SOURCES box2d/bridge.c box2d/test/mixing.purr NAME mixing PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/mixing_test.c)
target_include_directories(purr_box2d_mixing PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_mixing PRIVATE purr_box2d)
add_test(NAME purr_box2d_mixing COMMAND purr_box2d_mixing)

# A part turned off on its own, and with its body (box2d/test/parts_off_test.c)
purr_add_game(purr_box2d_parts_off SOURCES box2d/bridge.c box2d/test/parts_off.purr NAME parts_off PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/parts_off_test.c)
target_include_directories(purr_box2d_parts_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_parts_off PRIVATE purr_box2d)
add_test(NAME purr_box2d_parts_off COMMAND purr_box2d_parts_off)

# Each kind of collider turned off and on by its own `off` (box2d/test/shapes_off_test.c)
purr_add_game(purr_box2d_shapes_off SOURCES box2d/bridge.c box2d/test/shapes_off.purr NAME shapes_off PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/shapes_off_test.c)
target_include_directories(purr_box2d_shapes_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_shapes_off PRIVATE purr_box2d)
add_test(NAME purr_box2d_shapes_off COMMAND purr_box2d_shapes_off)

# ...and a collider of many pieces: slid over, dug and filled in, on a part and on a body that moves
purr_add_game(purr_box2d_many_pieces SOURCES box2d/bridge.c box2d/test/many_pieces.purr NAME many_pieces PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/many_pieces_test.c)
target_include_directories(purr_box2d_many_pieces PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_many_pieces PRIVATE purr_box2d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box2d_many_pieces PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_many_pieces PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_many_pieces COMMAND purr_box2d_many_pieces)
set_tests_properties(purr_box2d_many_pieces PROPERTIES TIMEOUT 300)

# Tilemaps the match changes, and their colliders
purr_add_game(purr_tiles SOURCES box2d/bridge.c tiles/test/tiles.purr tiles/test/rules.purr NAME tiles
    PACKAGES Box2D box2d/box2d.purr Tiles tiles/tiles.purr tiles/layout.purr tiles/places.purr tiles/colliders.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" tiles/test/tiles_test.c)
target_include_directories(purr_tiles PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_tiles PRIVATE purr_box2d)
if(TARGET purr_platform)
    target_compile_definitions(purr_tiles PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_tiles PRIVATE purr_platform)
endif()
add_test(NAME purr_tiles COMMAND purr_tiles)
set_tests_properties(purr_tiles PROPERTIES TIMEOUT 300)

# ...and a speed a game's system sets on a body with a Weight, the body's from then on as on one without: the package's
# own Weigh orders nothing of the game's inside the stage, where Leave would write over it
purr_add_game(purr_box2d_weight_speeds SOURCES box2d/bridge.c box2d/test/weight_speeds.purr NAME weight_speeds PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/weight_speeds_test.c)
target_include_directories(purr_box2d_weight_speeds PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_weight_speeds PRIVATE purr_box2d)
add_test(NAME purr_box2d_weight_speeds COMMAND purr_box2d_weight_speeds)

# A spinning body whose weight is off its place goes as fast as code said from the tick it's made in, and its center is
# known in that tick; what changes its shapes, or has it off, changes its speed as in Unity, or never, as in Godot
# (box2d/test/lopsided_test.c)
purr_add_game(purr_box2d_lopsided SOURCES box2d/bridge.c box2d/test/lopsided.purr NAME lopsided PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/lopsided_test.c)
target_include_directories(purr_box2d_lopsided PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_lopsided PRIVATE purr_box2d)
add_test(NAME purr_box2d_lopsided COMMAND purr_box2d_lopsided)

# What the package's Weigh costs a tick where no body has a Weight, built with the package as it is and with Weigh taken
# out of it, each with and without a weighed body's archetype (WEIGHABLE): `node packages/box2d/test/weigh_cost.mjs`
# builds them in the release preset and runs them turn about. Not part of the suites
if(NOT CMAKE_CROSSCOMPILING AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    set(box2d_without_weigh "${CMAKE_CURRENT_BINARY_DIR}/weigh_cost/box2d.purr")
    add_custom_command(OUTPUT "${box2d_without_weigh}"
        COMMAND "${CMAKE_COMMAND}" "-DIN=${CMAKE_CURRENT_SOURCE_DIR}/box2d/box2d.purr" "-DOUT=${box2d_without_weigh}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/box2d/test/weigh_cost_without.cmake"
        DEPENDS box2d/box2d.purr box2d/test/weigh_cost_without.cmake
        COMMENT "The Box2D package without Weigh"
        VERBATIM)
    foreach(variant IN ITEMS "" _without _weighable _weighable_without)
        set(package box2d/box2d.purr)
        if(variant MATCHES "_without")
            set(package "${box2d_without_weigh}")
        endif()
        set(defines "")
        if(variant MATCHES "_weighable")
            set(defines DEFINES WEIGHABLE)
        endif()
        purr_add_game(purr_box2d_perf_weigh${variant} SOURCES box2d/bridge.c box2d/test/weigh_cost.purr NAME weigh_cost
            PACKAGES Box2D "${package}" ${defines} HOST box2d/test/weigh_cost.c)
        target_link_libraries(purr_box2d_perf_weigh${variant} PRIVATE purr_box2d)
        set_target_properties(purr_box2d_perf_weigh${variant} PROPERTIES EXCLUDE_FROM_ALL TRUE)
    endforeach()
endif()

# Bodies sent to a place over a step (Target, Unity's Rigidbody2D.MovePosition and MoveRotation, as Unity's 2D has
# them): a kinematic one there to the bit with the speed it had, carrying what rides it and pushing what's in its way,
# a dynamic one where the step took it with gravity, each turned as far as it's sent about its center of mass, and a
# match set back to a snapshot, one whose target the next step takes among them, the same tick by tick
purr_add_game(purr_box2d_targets SOURCES box2d/bridge.c box2d/test/targets.purr NAME targets PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/targets_test.c)
target_include_directories(purr_box2d_targets PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_targets PRIVATE purr_box2d)
if(TARGET purr_platform)
    # Its steps shared out on the tick's threads
    target_compile_definitions(purr_box2d_targets PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_targets PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_targets COMMAND purr_box2d_targets)
set_tests_properties(purr_box2d_targets PROPERTIES TIMEOUT 120)

# How much a floor slows a ball that bounces on it with friction (box2d/test/bounces_test.c)
purr_add_game(purr_box2d_bounces SOURCES box2d/bridge.c box2d/test/bounces.purr NAME bounces PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/bounces_test.c)
target_include_directories(purr_box2d_bounces PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_bounces PRIVATE purr_box2d)
add_test(NAME purr_box2d_bounces COMMAND purr_box2d_bounces)
set_tests_properties(purr_box2d_bounces PROPERTIES TIMEOUT 120)

# How fast two bodies came together where they touch (Physics.TouchVelocity, Unity's Collision2D.relativeVelocity):
# with what code wrote, pushed and sent in the step that finds them touching and with their spin there, and a match set
# back to any of its ticks the same from there
purr_add_game(purr_box2d_speeds SOURCES box2d/bridge.c box2d/test/speeds.purr NAME speeds PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/speeds_test.c)
target_include_directories(purr_box2d_speeds PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_speeds PRIVATE purr_box2d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box2d_speeds PRIVATE BOX2D_TEST_JOBS)
    target_link_libraries(purr_box2d_speeds PRIVATE purr_platform)
endif()
add_test(NAME purr_box2d_speeds COMMAND purr_box2d_speeds)
set_tests_properties(purr_box2d_speeds PROPERTIES TIMEOUT 120)

# Where Box2D centers a body's weight (Physics.LocalCenterOf and CenterOf, Unity's Rigidbody2D.centerOfMass and
# worldCenterOfMass read), asked as a query is, of the world the last step left and of one made from the image
purr_add_game(purr_box2d_centers SOURCES box2d/bridge.c box2d/test/centers.purr NAME centers PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/centers_test.c)
target_include_directories(purr_box2d_centers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_centers PRIVATE purr_box2d)
add_test(NAME purr_box2d_centers COMMAND purr_box2d_centers)

# Box2D in a sharded world: each shard steps its own, a body that crosses a
# border is made anew on the shard it goes to, and neighbours' bodies near the
# border are copies.
purr_add_game(purr_box2d_shards SOURCES box2d/bridge.c box2d/test/shards.purr NAME game PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/shards_test.c)
target_include_directories(purr_box2d_shards PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_shards PRIVATE purr_box2d)
add_test(NAME purr_box2d_shards COMMAND purr_box2d_shards)
purr_add_game(purr_box2d_dug_shards SOURCES box2d/bridge.c box2d/test/dug_shards.purr NAME game PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/dug_shards_test.c)
target_include_directories(purr_box2d_dug_shards PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_dug_shards PRIVATE purr_box2d)
add_test(NAME purr_box2d_dug_shards COMMAND purr_box2d_dug_shards)

# Box3D's, the same way, and with the same flags for the same reason. Its tests'
# games are each built with the package as purr builds a game that lists it,
# the package's files before their own: a game needn't use all of a package.
file(GLOB box3d_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/box3d/box3d/src/*.c")
add_library(purr_box3d STATIC ${box3d_sources})
target_link_libraries(purr_box3d PRIVATE purr_flags)
# The tests' own games end at an assertion of its that fails, where a game says it and goes on (numbers.inc)
target_compile_definitions(purr_box3d INTERFACE PURR_PHYSICS_FAULTS_STOP)
target_compile_options(purr_box3d PRIVATE -w)
target_compile_options(purr_box3d PRIVATE $<$<CONFIG:Debug>:-O2>)
if(PURR_SANITIZE)
    target_compile_options(purr_box3d PRIVATE -fno-sanitize=nonnull-attribute)
endif()

# Bullets swept against each other (box3d/test/bullets_test.c), on Box3D alone; purr_perf_box3d_bullets says what it costs
add_executable(purr_box3d_bullets "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/bullets_test.c)
target_include_directories(purr_box3d_bullets PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(purr_box3d_bullets SYSTEM PRIVATE box3d/box3d/src)
target_link_libraries(purr_box3d_bullets PRIVATE purr purr_box3d)
if(NOT PURR_WEB)
    target_compile_definitions(purr_box3d_bullets PRIVATE BULLETS_THREADS)
endif()
add_test(NAME purr_box3d_bullets COMMAND purr_box3d_bullets)
set_tests_properties(purr_box3d_bullets PROPERTIES TIMEOUT 120)
# What a step's memory costs, on Box3D alone (box3d/test/allocators_test.c)
add_executable(purr_box3d_allocators "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/allocators_test.c)
target_include_directories(purr_box3d_allocators PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(purr_box3d_allocators SYSTEM PRIVATE box3d/box3d/src)
target_link_libraries(purr_box3d_allocators PRIVATE purr purr_box3d)
add_test(NAME purr_box3d_allocators COMMAND purr_box3d_allocators)
# A world taken to another address, on Box3D alone (box3d/test/rebase_test.c)
add_executable(purr_box3d_rebase "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/rebase_test.c)
target_include_directories(purr_box3d_rebase PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(purr_box3d_rebase SYSTEM PRIVATE box3d/box3d/src)
target_link_libraries(purr_box3d_rebase PRIVATE purr purr_box3d)
add_test(NAME purr_box3d_rebase COMMAND purr_box3d_rebase)
add_executable(purr_perf_box3d_bullets EXCLUDE_FROM_ALL box3d/test/bullets_perf.c)
target_include_directories(purr_perf_box3d_bullets SYSTEM PRIVATE box3d/box3d/src)
target_link_libraries(purr_perf_box3d_bullets PRIVATE purr purr_box3d)

purr_add_game(purr_box3d_stack SOURCES box3d/bridge.c box3d/test/stack.purr NAME game PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/stack_test.c)
target_include_directories(purr_box3d_stack PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_stack PRIVATE purr_box3d)
if(TARGET purr_platform)
    # Its steps on the tick's threads
    target_compile_definitions(purr_box3d_stack PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_stack PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_stack COMMAND purr_box3d_stack)
# A step in 3D is several of Box2D's
set_tests_properties(purr_box3d_stack PROPERTIES TIMEOUT 300)

# What a body's locks cost, and that they change nothing else (locks_test.c)
purr_add_game(purr_box3d_locks SOURCES box3d/bridge.c box3d/test/locks.purr NAME locks PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/locks_test.c)
target_include_directories(purr_box3d_locks PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_locks PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_locks PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_locks PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_locks COMMAND purr_box3d_locks)

# A joining process has never ticked Box3D: its resident kind has to be
# registered before either form of the first world can be unpacked.
purr_add_game(purr_box3d_join SOURCES box3d/bridge.c box3d/test/stack.purr NAME game PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_link_libraries(purr_box3d_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")
set_tests_properties(purr_box3d_join PROPERTIES TIMEOUT 120)

purr_package_order_test(purr_box3d_order Box3D "${CMAKE_CURRENT_SOURCE_DIR}/box3d/box3d.purr" "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test")

# What a game does with it, as purr_box2d_course is for Box2D.
purr_add_game(purr_box3d_course SOURCES box3d/bridge.c box3d/test/course.purr NAME course PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/course_test.c)
target_include_directories(purr_box3d_course PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_course PRIVATE purr_box3d)
add_test(NAME purr_box3d_course COMMAND purr_box3d_course)
set_tests_properties(purr_box3d_course PROPERTIES TIMEOUT 300)

# Chunks round viewers on physics bodies, which have a Body for a place and no Transform (packages/chunks)
foreach(dimensions IN ITEMS 2 3)
    purr_add_game(purr_chunks_bodies${dimensions}d
        SOURCES box${dimensions}d/bridge.c chunks/test/bodies${dimensions}d.purr NAME bodies
        PACKAGES Box${dimensions}D box${dimensions}d/box${dimensions}d.purr Chunks chunks/chunks.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" chunks/test/bodies_test.c)
    target_include_directories(purr_chunks_bodies${dimensions}d PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_chunks_bodies${dimensions}d PRIVATE CHUNKS_DIMENSIONS=${dimensions})
    target_link_libraries(purr_chunks_bodies${dimensions}d PRIVATE purr_box${dimensions}d)
    add_test(NAME purr_chunks_bodies${dimensions}d COMMAND purr_chunks_bodies${dimensions}d)
endforeach()

# What it says of bodies that touch: a sensor's touches told apart, and the
# points where two bodies touch, asked where they're wanted.
purr_add_game(purr_box3d_touching SOURCES box3d/bridge.c box3d/test/touching.purr NAME touching PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/touching_test.c)
target_include_directories(purr_box3d_touching PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_touching PRIVATE purr_box3d)
add_test(NAME purr_box3d_touching COMMAND purr_box3d_touching)
set_tests_properties(purr_box3d_touching PROPERTIES TIMEOUT 300)

# ...told once for each pair of bodies, whatever colliders they have, where a host asks so (Physics.touchesPerBody): a
# ball that crosses three, one destroyed, all of them destroyed or turned off, two sensors, a landing on two
purr_add_game(purr_box3d_body_touches SOURCES box3d/bridge.c box3d/test/body_touches.purr NAME body_touches PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/body_touches_test.c)
target_include_directories(purr_box3d_body_touches PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_body_touches PRIVATE purr_box3d)
add_test(NAME purr_box3d_body_touches COMMAND purr_box3d_body_touches)

# A match in centimeters (Unreal's): Box3D told how many make a meter
purr_add_game(purr_box3d_units SOURCES box3d/bridge.c box3d/test/units.purr NAME units PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/units_test.c)
target_include_directories(purr_box3d_units PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_units PRIVATE purr_box3d)
add_test(NAME purr_box3d_units COMMAND purr_box3d_units)
set_tests_properties(purr_box3d_units PROPERTIES TIMEOUT 120)

# Box3D in a sharded world: each shard steps its own, a body that crosses a
# border is made anew on the shard it goes to, and neighbours' bodies near the
# border are copies.
purr_add_game(purr_box3d_shards SOURCES box3d/bridge.c box3d/test/shards.purr NAME game PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/shards_test.c)
target_include_directories(purr_box3d_shards PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_shards PRIVATE purr_box3d)
add_test(NAME purr_box3d_shards COMMAND purr_box3d_shards)

# Bodies that code puts to sleep and wakes, as purr_box2d_sleep is for Box2D,
# with every image in parts compared with the image written whole.
purr_add_game(purr_box3d_sleep SOURCES box3d/bridge.c box3d/test/sleep.purr NAME sleeping PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/sleep_test.c)
target_include_directories(purr_box3d_sleep PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_sleep PRIVATE purr_box3d)
add_test(NAME purr_box3d_sleep COMMAND purr_box3d_sleep)
set_tests_properties(purr_box3d_sleep PROPERTIES TIMEOUT 300)

# Its image written as what changed of the last one, against the image written
# whole: a match of its own, so that the one above keeps its pinned hashes, and
# Box3D by itself.
purr_add_game(purr_box3d_parts SOURCES box3d/bridge.c box3d/test/yard.purr NAME yard PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/parts_test.c)
target_include_directories(purr_box3d_parts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_parts PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_parts PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_parts PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_parts COMMAND purr_box3d_parts)
set_tests_properties(purr_box3d_parts PROPERTIES TIMEOUT 300)
# Its state taken from one arena to another
purr_add_game(purr_box3d_arenas SOURCES box3d/bridge.c box3d/test/arenas.purr NAME arenas PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/arenas_test.c)
target_include_directories(purr_box3d_arenas PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_arenas PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_arenas PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_arenas PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_arenas COMMAND purr_box3d_arenas)
set_tests_properties(purr_box3d_arenas PROPERTIES TIMEOUT 300)
# What OverlapParts gives: the entity of each shape met, a part's for a part's shape, as Unity's Physics overlaps give
# the child collider (the C# front end's Overlap helpers ask it)
purr_add_game(purr_box3d_overlap_parts SOURCES box3d/bridge.c box3d/test/overlap_parts.purr NAME overlapping_parts3d PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/overlap_parts_test.c)
target_include_directories(purr_box3d_overlap_parts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_overlap_parts PRIVATE purr_box3d)
add_test(NAME purr_box3d_overlap_parts COMMAND purr_box3d_overlap_parts)

# A client's tick of its projection, which has none of Box3D's own state:
# Box3D's world made again from the bodies, asked what the server's was.
purr_add_game(purr_box3d_projected SOURCES box3d/bridge.c box3d/test/projected.purr NAME projected PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/projected_test.c)
target_include_directories(purr_box3d_projected PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_projected PRIVATE purr_box3d)
add_test(NAME purr_box3d_projected COMMAND purr_box3d_projected)

purr_add_game(purr_box2d_rewind SOURCES box2d/bridge.c box2d/test/rewind.purr NAME rewind PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/rewind_test.c)
target_include_directories(purr_box2d_rewind PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_rewind PRIVATE purr_box2d)
add_test(NAME purr_box2d_rewind COMMAND purr_box2d_rewind)

purr_add_game(purr_box3d_rewind SOURCES box3d/bridge.c box3d/test/rewind.purr NAME rewind PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/rewind_test.c)
target_include_directories(purr_box3d_rewind PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_rewind PRIVATE purr_box3d)
add_test(NAME purr_box3d_rewind COMMAND purr_box3d_rewind)

foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_query_all
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/query_all.purr NAME queries
        PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box${dimension}d/test/query_all_test.c)
    target_include_directories(purr_box${dimension}d_query_all PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_box${dimension}d_query_all PRIVATE purr_box${dimension}d)
    if(TARGET purr_platform)
        target_compile_definitions(purr_box${dimension}d_query_all PRIVATE QUERY_ALL_JOBS)
        target_link_libraries(purr_box${dimension}d_query_all PRIVATE purr_platform)
    endif()
    add_test(NAME purr_box${dimension}d_query_all COMMAND purr_box${dimension}d_query_all)
endforeach()

purr_add_game(purr_box3d_mesh SOURCES box3d/bridge.c box3d/test/mesh.purr NAME mesh PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/mesh_test.c)
target_include_directories(purr_box3d_mesh PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_mesh PRIVATE purr_box3d)
add_test(NAME purr_box3d_mesh COMMAND purr_box3d_mesh)
set_tests_properties(purr_box3d_mesh PROPERTIES TIMEOUT 120)

# A level of one big mesh: what a tick copies, a joiner is sent and a rewound query lists of it
purr_add_game(purr_box3d_level SOURCES box3d/bridge.c box3d/test/level.purr NAME level PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/level_test.c)
target_include_directories(purr_box3d_level PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_level PRIVATE purr_box3d)
add_test(NAME purr_box3d_level COMMAND purr_box3d_level)
set_tests_properties(purr_box3d_level PROPERTIES TIMEOUT 120)

# Meshes as the Unity editor exports them, from assets
purr_add_game(purr_box3d_baked SOURCES box3d/bridge.c box3d/test/baked.purr NAME baked PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/baked_test.c)
target_include_directories(purr_box3d_baked PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_baked PRIVATE purr_box3d)
add_test(NAME purr_box3d_baked COMMAND purr_box3d_baked)
set_tests_properties(purr_box3d_baked PROPERTIES TIMEOUT 120)

# A level in the pack, which a player who joins is told of by its assets (box3d/named.inc)
purr_add_game(purr_box3d_shipped SOURCES box3d/bridge.c box3d/test/shipped.purr NAME shipped PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/shipped_test.c)
target_include_directories(purr_box3d_shipped PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_shipped PRIVATE purr_box3d)
add_test(NAME purr_box3d_shipped COMMAND purr_box3d_shipped)
set_tests_properties(purr_box3d_shipped PROPERTIES TIMEOUT 120)

# ...and its lists written out as numbers, as Godot's and Unreal's bakes write a level
purr_add_game(purr_box3d_written SOURCES box3d/bridge.c box3d/test/written.purr NAME written PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/written_test.c)
target_include_directories(purr_box3d_written PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_written PRIVATE purr_box3d)
add_test(NAME purr_box3d_written COMMAND purr_box3d_written)
set_tests_properties(purr_box3d_written PROPERTIES TIMEOUT 120)

# ...and one whose triangles share no points, which a body slides over as over one whose do
purr_add_game(purr_box3d_edges SOURCES box3d/bridge.c box3d/test/edges.purr NAME edges PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/edges_test.c)
target_include_directories(purr_box3d_edges PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_edges PRIVATE purr_box3d)
add_test(NAME purr_box3d_edges COMMAND purr_box3d_edges)
set_tests_properties(purr_box3d_edges PROPERTIES TIMEOUT 120)

# ...and the room the build makes for the meshes of a game that has more than any match has room for
add_test(NAME purr_box3d_room
    COMMAND "${CMAKE_COMMAND}" "-DPURRC=${PURRC_PATH}" "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/shipped.purr"
        "-DPACKAGE=${CMAKE_CURRENT_SOURCE_DIR}/box3d/box3d.purr" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_room"
        "-DBUILD_CC=${PURR_BUILD_CC}" "-DBUILD_INCLUDE=${PROJECT_SOURCE_DIR}/engine/include"
        "-DBUILD_ENGINE=${PROJECT_SOURCE_DIR}/engine/src" -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/room.cmake")

# A hull moved without cooking it again (HullCollider's move): where a ray finds it, the same from its rest and move
# alone, and what it costs a tick beside a box
purr_add_game(purr_box3d_moved_hull SOURCES box3d/bridge.c box3d/test/moved_hull.purr NAME moved_hull PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/moved_hull_test.c)
target_include_directories(purr_box3d_moved_hull PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(purr_box3d_moved_hull SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/box3d/box3d/src")
target_link_libraries(purr_box3d_moved_hull PRIVATE purr_box3d)
add_test(NAME purr_box3d_moved_hull COMMAND purr_box3d_moved_hull)
set_tests_properties(purr_box3d_moved_hull PROPERTIES TIMEOUT 120)
purr_add_game(purr_box3d_moved_mesh SOURCES box3d/bridge.c box3d/test/moved_mesh.purr NAME moved_mesh PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/moved_mesh_test.c)
target_include_directories(purr_box3d_moved_mesh PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(purr_box3d_moved_mesh SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/box3d/box3d/src")
target_link_libraries(purr_box3d_moved_mesh PRIVATE purr_box3d)
add_test(NAME purr_box3d_moved_mesh COMMAND purr_box3d_moved_mesh)
set_tests_properties(purr_box3d_moved_mesh PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_joints SOURCES box3d/bridge.c box3d/test/joints.purr NAME joints PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/joints_test.c)
target_include_directories(purr_box3d_joints PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_joints PRIVATE purr_box3d)
add_test(NAME purr_box3d_joints COMMAND purr_box3d_joints)
set_tests_properties(purr_box3d_joints PROPERTIES TIMEOUT 120)

# What code leaves in a body, a target, a shape or the world's settings, a number that isn't one, doesn't end the program
purr_add_game(purr_box3d_numbers SOURCES box3d/bridge.c box3d/test/numbers.purr NAME numbers PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/numbers_test.c)
target_include_directories(purr_box3d_numbers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_numbers PRIVATE purr_box3d)
add_test(NAME purr_box3d_numbers COMMAND purr_box3d_numbers)
set_tests_properties(purr_box3d_numbers PROPERTIES TIMEOUT 120)

# What Box3D can't make, a shape or a joint, is said once with its entity's name; a cone past 90 degrees and limits given
# the other way around are held
purr_add_game(purr_box3d_refused SOURCES box3d/bridge.c box3d/test/refused.purr NAME refused PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/refused_test.c)
target_include_directories(purr_box3d_refused PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_refused PRIVATE purr_box3d)
add_test(NAME purr_box3d_refused COMMAND purr_box3d_refused)
set_tests_properties(purr_box3d_refused PROPERTIES TIMEOUT 120)

# ...and the drives of a slider, a hinge and a ball (JointDrive)
purr_add_game(purr_box3d_drives SOURCES box3d/bridge.c box3d/test/drives.purr NAME drives PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/drives_test.c)
target_include_directories(purr_box3d_drives PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_drives PRIVATE purr_box3d)
add_test(NAME purr_box3d_drives COMMAND purr_box3d_drives)
set_tests_properties(purr_box3d_drives PROPERTIES TIMEOUT 120)

# ...and the springs the engines' joints make of them, beside the ones they made before
purr_add_game(purr_box3d_springs SOURCES box3d/bridge.c box3d/test/springs.purr NAME springs PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/springs_test.c)
target_include_directories(purr_box3d_springs PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_springs PRIVATE purr_box3d)
add_test(NAME purr_box3d_springs COMMAND purr_box3d_springs)
set_tests_properties(purr_box3d_springs PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_complete SOURCES box3d/bridge.c box3d/test/complete.purr NAME complete PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/complete_test.c)
target_include_directories(purr_box3d_complete PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_complete PRIVATE purr_box3d)
add_test(NAME purr_box3d_complete COMMAND purr_box3d_complete)
set_tests_properties(purr_box3d_complete PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_complete_join SOURCES box3d/bridge.c box3d/test/complete.purr NAME complete PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_complete_join PRIVATE BOX3D_JOIN_HEADER="complete.h")
target_link_libraries(purr_box3d_complete_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_complete_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_complete_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_complete_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")

purr_add_game(purr_box3d_joints_join SOURCES box3d/bridge.c box3d/test/joints.purr NAME joints PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_joints_join PRIVATE BOX3D_JOIN_HEADER="joints.h")
target_link_libraries(purr_box3d_joints_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_joints_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_joints_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_joints_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")

purr_add_game(purr_box3d_mesh_join SOURCES box3d/bridge.c box3d/test/mesh.purr NAME mesh PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_mesh_join PRIVATE BOX3D_JOIN_HEADER="mesh.h")
target_link_libraries(purr_box3d_mesh_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_mesh_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_mesh_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_mesh_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")
set_tests_properties(purr_box3d_mesh_join PROPERTIES TIMEOUT 120)

# Shapes as Unity makes them: turned boxes and capsules, a body's mass set over its shapes', and materials; and the
# same game joined, with a turned shape and a set mass in what's sent and changed in the ticks after
purr_add_game(purr_box3d_shapes SOURCES box3d/bridge.c box3d/test/shapes.purr NAME shapes PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/shapes_test.c)
target_include_directories(purr_box3d_shapes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_shapes PRIVATE purr_box3d)
add_test(NAME purr_box3d_shapes COMMAND purr_box3d_shapes)
set_tests_properties(purr_box3d_shapes PROPERTIES TIMEOUT 120)

# Filters as ApplyFilters keeps them: none read at rest, a filter written and a shape made each applied in its tick,
# and a match set back to a snapshot, one that wrote a filter after the step among them, the same tick by tick
purr_add_game(purr_box3d_filters SOURCES box3d/bridge.c box3d/test/filters.purr NAME filters PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/filters_test.c)
target_include_directories(purr_box3d_filters PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_filters PRIVATE purr_box3d)
add_test(NAME purr_box3d_filters COMMAND purr_box3d_filters)
set_tests_properties(purr_box3d_filters PROPERTIES TIMEOUT 120)

# A collider turned off, or made a sensor, from code weighs nothing in its body (box3d/test/switched_test.c)
purr_add_game(purr_box3d_switched SOURCES box3d/bridge.c box3d/test/switched.purr NAME switched PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/switched_test.c)
target_include_directories(purr_box3d_switched PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_switched PRIVATE purr_box3d)
add_test(NAME purr_box3d_switched COMMAND purr_box3d_switched)
set_tests_properties(purr_box3d_switched PROPERTIES TIMEOUT 120)

# A spinning body whose weight is off its place goes as fast as code said from the tick it's made in, whatever becomes of its
# shapes, and its center is known in that tick (box3d/test/lopsided_test.c)
purr_add_game(purr_box3d_lopsided SOURCES box3d/bridge.c box3d/test/lopsided.purr NAME lopsided PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/lopsided_test.c)
target_include_directories(purr_box3d_lopsided PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_lopsided PRIVATE purr_box3d)
add_test(NAME purr_box3d_lopsided COMMAND purr_box3d_lopsided)
set_tests_properties(purr_box3d_lopsided PROPERTIES TIMEOUT 120)

# A push given in the tick that changes what a body is, or puts it back in the world (box3d/test/pushes_test.c)
purr_add_game(purr_box3d_pushes SOURCES box3d/bridge.c box3d/test/pushes.purr NAME pushes PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/pushes_test.c)
target_include_directories(purr_box3d_pushes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_pushes PRIVATE purr_box3d)
add_test(NAME purr_box3d_pushes COMMAND purr_box3d_pushes)

# Where the weight of a body that no force moves is (box3d/test/held_test.c)
purr_add_game(purr_box3d_held SOURCES box3d/bridge.c box3d/test/held.purr NAME held PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/held_test.c)
target_include_directories(purr_box3d_held PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_held PRIVATE purr_box3d)
add_test(NAME purr_box3d_held COMMAND purr_box3d_held)

# A car moved to another place without its wheels, on each kind of joint (box3d/test/stretched_test.c)
purr_add_game(purr_box3d_stretched SOURCES box3d/bridge.c box3d/test/stretched.purr NAME stretched PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/stretched_test.c)
target_include_directories(purr_box3d_stretched PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_stretched PRIVATE purr_box3d)
add_test(NAME purr_box3d_stretched COMMAND purr_box3d_stretched)

# What a ball that hits the ground hard spins at (box3d/test/spin_test.c)
purr_add_game(purr_box3d_spin SOURCES box3d/bridge.c box3d/test/spin.purr NAME spin PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/spin_test.c)
target_include_directories(purr_box3d_spin PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_spin PRIVATE purr_box3d)
add_test(NAME purr_box3d_spin COMMAND purr_box3d_spin)

# ...and how fast one may that the engine's project says a limit for, or its own (box3d/test/spin_limits_test.c)
purr_add_game(purr_box3d_spin_limits SOURCES box3d/bridge.c box3d/test/spin_limits.purr NAME spin_limits PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/spin_limits_test.c)
target_include_directories(purr_box3d_spin_limits PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_spin_limits PRIVATE purr_box3d)
add_test(NAME purr_box3d_spin_limits COMMAND purr_box3d_spin_limits)

# Bodies whose surface goes while they stay where they are (box3d/test/belts_test.c)
purr_add_game(purr_box3d_belts SOURCES box3d/bridge.c box3d/test/belts.purr NAME belts PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/belts_test.c)
target_include_directories(purr_box3d_belts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_belts PRIVATE purr_box3d)
add_test(NAME purr_box3d_belts COMMAND purr_box3d_belts)

# How the friction and the bounce of two shapes become one, where they say how (box3d/test/mixing_test.c)
purr_add_game(purr_box3d_mixing SOURCES box3d/bridge.c box3d/test/mixing.purr NAME mixing PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/mixing_test.c)
target_include_directories(purr_box3d_mixing PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_mixing PRIVATE purr_box3d)
add_test(NAME purr_box3d_mixing COMMAND purr_box3d_mixing)

# How much a floor slows a ball that bounces on it with friction (box3d/test/bounces_test.c)
purr_add_game(purr_box3d_bounces SOURCES box3d/bridge.c box3d/test/bounces.purr NAME bounces PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/bounces_test.c)
target_include_directories(purr_box3d_bounces PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_bounces PRIVATE purr_box3d)
add_test(NAME purr_box3d_bounces COMMAND purr_box3d_bounces)
set_tests_properties(purr_box3d_bounces PROPERTIES TIMEOUT 120)

# A part turned off on its own, and with its body (box3d/test/parts_off_test.c)
purr_add_game(purr_box3d_parts_off SOURCES box3d/bridge.c box3d/test/parts_off.purr NAME parts_off PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/parts_off_test.c)
target_include_directories(purr_box3d_parts_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_parts_off PRIVATE purr_box3d)
add_test(NAME purr_box3d_parts_off COMMAND purr_box3d_parts_off)
set_tests_properties(purr_box3d_parts_off PROPERTIES TIMEOUT 120)

# Each kind of collider turned off and on by its own `off` (box3d/test/shapes_off_test.c)
purr_add_game(purr_box3d_shapes_off SOURCES box3d/bridge.c box3d/test/shapes_off.purr NAME shapes_off PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/shapes_off_test.c)
target_include_directories(purr_box3d_shapes_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_shapes_off PRIVATE purr_box3d)
add_test(NAME purr_box3d_shapes_off COMMAND purr_box3d_shapes_off)
set_tests_properties(purr_box3d_shapes_off PROPERTIES TIMEOUT 120)

# What a system's C changes of the match's heap, held to what the schedule knows it changes (PURR_HEAP_CHECKS): a
# filter taken away with a copy of the world held across the tick, as a match holds its snapshots
purr_add_game(purr_box3d_heap_writers SOURCES box3d/bridge.c box3d/test/filters.purr NAME filters PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/heap_writers_test.c)
target_include_directories(purr_box3d_heap_writers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_heap_writers PRIVATE purr_box3d)
add_test(NAME purr_box3d_heap_writers COMMAND purr_box3d_heap_writers)
set_tests_properties(purr_box3d_heap_writers PROPERTIES TIMEOUT 120)

# Bodies sent to a place over a step (Target): a kinematic one there to the bit and no further, carrying what rides it and
# pushing what's in its way, a dynamic one put there, and a match set back to a snapshot, one whose target the next
# step takes among them, the same tick by tick; and the same game joined, while its bodies are being sent
purr_add_game(purr_box3d_targets SOURCES box3d/bridge.c box3d/test/targets.purr NAME targets PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/targets_test.c)
target_include_directories(purr_box3d_targets PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_targets PRIVATE purr_box3d)
if(TARGET purr_platform)
    # Its steps shared out on the tick's threads
    target_compile_definitions(purr_box3d_targets PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_targets PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_targets COMMAND purr_box3d_targets)
set_tests_properties(purr_box3d_targets PROPERTIES TIMEOUT 120)

# ...and how fast one says it goes there, which it goes on at when it's let go of, and is still by itself
purr_add_game(purr_box3d_sent SOURCES box3d/bridge.c box3d/test/sent.purr NAME sent PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/sent_test.c)
target_include_directories(purr_box3d_sent PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_sent PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_sent PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_sent PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_sent COMMAND purr_box3d_sent)
set_tests_properties(purr_box3d_sent PROPERTIES TIMEOUT 120)

# How fast two bodies came together (Physics.TouchVelocity, Unity's Collision.relativeVelocity): dynamic ones with what
# code wrote and pushed in the step that finds them touching, kinematic ones by how fast they were sent, and a match
# set back to any of its ticks the same from there
purr_add_game(purr_box3d_speeds SOURCES box3d/bridge.c box3d/test/speeds.purr NAME speeds PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/speeds_test.c)
target_include_directories(purr_box3d_speeds PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_speeds PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_speeds PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_speeds PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_speeds COMMAND purr_box3d_speeds)
set_tests_properties(purr_box3d_speeds PROPERTIES TIMEOUT 120)

# What a touch's handler pays to ask that, against the look back at the tick before it was, and against no question
# (box3d/test/speeds_cost.c): built by name in the release preset. Not part of the suites
if(NOT CMAKE_CROSSCOMPILING AND NOT PURR_WEB AND NOT PURR_ANDROID AND NOT PURR_IOS)
    foreach(dimensions IN ITEMS 2 3)
        foreach(variant IN ITEMS "" ASKS LOOKS_BACK)
            set(defines "")
            if(variant)
                set(defines DEFINES ${variant})
            endif()
            string(TOLOWER "purr_box${dimensions}d_perf_speeds_${variant}" cost)
            purr_add_game(${cost} SOURCES box${dimensions}d/bridge.c box${dimensions}d/test/speeds_cost.purr NAME speeds_cost
                PACKAGES Box${dimensions}D box${dimensions}d/box${dimensions}d.purr ${defines} HOST box3d/test/speeds_cost.c)
            target_link_libraries(${cost} PRIVATE purr_box${dimensions}d)
            set_target_properties(${cost} PROPERTIES EXCLUDE_FROM_ALL TRUE)
        endforeach()
    endforeach()
endif()

# Cars on wheels (Wheel, Unity's WheelCollider): the ones Unity was measured with, driven, steered, braked, on slopes,
# on a body that moves and at the end of their travel, against its numbers; what wakes one at rest; numbers that aren't
# any; the same from a snapshot and on the tick's threads; and one joined as it rolls
purr_add_game(purr_box3d_wheels SOURCES box3d/bridge.c box3d/test/wheels.purr NAME wheels PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/wheels_test.c)
target_include_directories(purr_box3d_wheels PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_wheels PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_wheels PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_wheels PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_wheels COMMAND purr_box3d_wheels)
set_tests_properties(purr_box3d_wheels PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_wheels_join SOURCES box3d/bridge.c box3d/test/wheels.purr NAME wheels PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_wheels_join PRIVATE BOX3D_JOIN_HEADER="wheels.h")
target_link_libraries(purr_box3d_wheels_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_wheels_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_wheels_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_wheels_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")

# Cars driven by their pedals (Car): how fast they go, stop, turn and lean, asleep, from a snapshot, and what one costs
purr_add_game(purr_box3d_pedals SOURCES box3d/bridge.c box3d/test/pedals.purr NAME pedals PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/pedals_test.c)
target_include_directories(purr_box3d_pedals PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_pedals PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_pedals PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_pedals PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_pedals COMMAND purr_box3d_pedals)
set_tests_properties(purr_box3d_pedals PROPERTIES TIMEOUT 120)

# Cars of packages/vehicles, Bullet's raycast vehicle and so Godot's VehicleBody3D: where Godot's went, driven, steered,
# braked and sliding, and what one costs
purr_add_game(purr_vehicles SOURCES box3d/bridge.c vehicles/test/cars.purr NAME cars
    PACKAGES Box3D box3d/box3d.purr Vehicles vehicles/vehicles.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" vehicles/test/cars_test.c)
target_include_directories(purr_vehicles PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_vehicles PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_vehicles PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_vehicles PRIVATE purr_platform)
endif()
add_test(NAME purr_vehicles COMMAND purr_vehicles)
set_tests_properties(purr_vehicles PROPERTIES TIMEOUT 120)

# ...and driven by their pedals (DriveCar): each of a car's settings is what it says
purr_add_game(purr_vehicles_pedals SOURCES box3d/bridge.c vehicles/test/pedals.purr NAME pedals
    PACKAGES Box3D box3d/box3d.purr Vehicles vehicles/vehicles.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" vehicles/test/pedals_test.c)
target_include_directories(purr_vehicles_pedals PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_vehicles_pedals PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_vehicles_pedals PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_vehicles_pedals PRIVATE purr_platform)
endif()
add_test(NAME purr_vehicles_pedals COMMAND purr_vehicles_pedals)
set_tests_properties(purr_vehicles_pedals PROPERTIES TIMEOUT 120)

# packages/godot: a CharacterBody2D and 3D's normals on the ground and in the air, grounded and Floating, Godot's own math,
# and its collision layers over Box's filters, each as Godot 4.7.2 answers
purr_add_game(purr_godot_package SOURCES box2d/bridge.c box3d/bridge.c godot/test/godot.purr NAME godot
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot
        godot/character2d.purr godot/character3d.purr godot/csharp.purr godot/filters.purr godot/input.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/godot_test.c)
target_include_directories(purr_godot_package PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_package PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_package COMMAND purr_godot_package)
set_tests_properties(purr_godot_package PROPERTIES TIMEOUT 120)

# Its characters on slopes, each where Godot 4.7.2 has it
purr_add_game(purr_godot_slopes SOURCES box2d/bridge.c box3d/bridge.c godot/test/slopes.purr NAME slopes
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/character2d.purr godot/character3d.purr godot/filters.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/slopes_test.c)
target_include_directories(purr_godot_slopes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_slopes PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_slopes COMMAND purr_godot_slopes)
set_tests_properties(purr_godot_slopes PROPERTIES TIMEOUT 120)

# Its TileMapLayers whose tiles code changes
purr_add_game(purr_godot_tile_layers SOURCES box2d/bridge.c godot/test/tile_layers.purr NAME tile_layers
    PACKAGES Box2D box2d/box2d.purr Tiles tiles/tiles.purr tiles/layout.purr tiles/places.purr tiles/colliders.purr Godot godot/tiles.purr godot/rects.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/tile_layers_test.c)
target_include_directories(purr_godot_tile_layers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_tile_layers PRIVATE purr_box2d)
add_test(NAME purr_godot_tile_layers COMMAND purr_godot_tile_layers)
set_tests_properties(purr_godot_tile_layers PROPERTIES TIMEOUT 120)

# ...and pressed against walls, into corners and into each other
purr_add_game(purr_godot_steady SOURCES box2d/bridge.c box3d/bridge.c godot/test/steady.purr NAME steady
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/character2d.purr godot/character3d.purr godot/filters.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/steady_test.c)
target_include_directories(purr_godot_steady PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_steady PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_steady COMMAND purr_godot_steady)
set_tests_properties(purr_godot_steady PROPERTIES TIMEOUT 120)
# ...and on a tilemap's outline, whose floor and walls are one collider
purr_add_game(purr_godot_tiles SOURCES box2d/bridge.c godot/test/tiles.purr NAME tiles
    PACKAGES Box2D box2d/box2d.purr Godot godot/character2d.purr godot/filters.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/tiles_test.c)
target_include_directories(purr_godot_tiles PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_tiles PRIVATE purr_box2d)
add_test(NAME purr_godot_tiles COMMAND purr_godot_tiles)
# ...and off a lift, by each Platform On Leave
purr_add_game(purr_godot_leaving SOURCES box2d/bridge.c box3d/bridge.c godot/test/leaving.purr NAME leaving
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/character2d.purr godot/character3d.purr godot/filters.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/leaving_test.c)
target_include_directories(purr_godot_leaving PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_leaving PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_leaving COMMAND purr_godot_leaving)
# ...and rigid bodies pushed at a place, whose shape isn't around where they are
purr_add_game(purr_godot_pushes SOURCES box2d/bridge.c box3d/bridge.c godot/test/pushes.purr NAME pushes
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/pushes.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/pushes_test.c)
target_include_directories(purr_godot_pushes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_pushes PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_pushes COMMAND purr_godot_pushes)
# ...and frozen ones that code moves
purr_add_game(purr_godot_frozen SOURCES box2d/bridge.c godot/test/frozen.purr NAME frozen PACKAGES Box2D box2d/box2d.purr Godot godot/frozen.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/frozen_test.c)
target_include_directories(purr_godot_frozen PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_frozen PRIVATE purr_box2d)
add_test(NAME purr_godot_frozen COMMAND purr_godot_frozen)
# ...and ones with a Linear and an Angular Damp
purr_add_game(purr_godot_damping SOURCES box2d/bridge.c box3d/bridge.c godot/test/damping.purr NAME damping
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/pushes.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/damping_test.c)
target_include_directories(purr_godot_damping PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_damping PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_damping COMMAND purr_godot_damping)

# Where the bodies of a scene code spawns are, in the tick that spawns it and after
purr_add_game(purr_godot_scene_bodies SOURCES box2d/bridge.c box3d/bridge.c godot/test/scenes.purr godot/test/scenes.tprefab NAME scenes
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/scenes.purr godot/process.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/scenes_test.c)
target_include_directories(purr_godot_scene_bodies PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_scene_bodies PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_scene_bodies COMMAND purr_godot_scene_bodies)

# What code adds to the tree's root, to the scene the match has and to an `owner`, over a scene change
purr_add_game(purr_godot_scene_kept SOURCES box3d/bridge.c godot/test/kept.purr godot/test/kept.tprefab NAME kept
    PACKAGES Box3D box3d/box3d.purr Godot godot/scenes.purr godot/process.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/kept_test.c)
target_include_directories(purr_godot_scene_kept PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_scene_kept PRIVATE purr_box3d)
add_test(NAME purr_godot_scene_kept COMMAND purr_godot_scene_kept)

# A NavigationObstacle3D by each of its settings, on a node and from code, and a NavigationRegion3D that's switched
purr_add_game(purr_godot_obstacles SOURCES navigation/test/rooms.purrbake godot/test/obstacles.purr NAME obstacles
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr navigation/obstacle.purr Geometry geometry/geometry.purr
        Godot godot/obstacles.purr godot/process.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/obstacles_test.c)
target_include_directories(purr_godot_obstacles PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_godot_obstacles COMMAND purr_godot_obstacles)

# What code asks and sets of a NavigationLink3D
purr_add_game(purr_godot_links SOURCES godot/test/links.purr NAME links
    PACKAGES Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/follower.purr navigation/cut.purr navigation/obstacle.purr navigation/link.purr Geometry geometry/geometry.purr
        Godot godot/links.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/links_test.c)
target_include_directories(purr_godot_links PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_test(NAME purr_godot_links COMMAND purr_godot_links)

# What 1,000 of its characters cost a tick, in each dimension
purr_add_game(purr_godot_crowd SOURCES box2d/bridge.c box3d/bridge.c godot/test/crowd.purr NAME crowd
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Godot godot/character2d.purr godot/character3d.purr godot/filters.purr godot/math.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" godot/test/crowd_test.c)
target_include_directories(purr_godot_crowd PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_godot_crowd PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_godot_crowd COMMAND purr_godot_crowd)
set_tests_properties(purr_godot_crowd PROPERTIES TIMEOUT 120)

# Characters moved by code (CharacterController, Unity's CharacterController.Move): walkers on the floor, at a wall, on
# ground under and over the slope limit, at a step under and over the step offset, off a ledge, pushed by a kinematic
# box and stopped by a dynamic one, and ones whose motion or sizes aren't any; the same from a snapshot and on the
# tick's threads
purr_add_game(purr_box3d_mover SOURCES box3d/bridge.c box3d/test/mover.purr NAME mover PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/mover_test.c)
target_include_directories(purr_box3d_mover PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_mover PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_mover PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_mover PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_mover COMMAND purr_box3d_mover)
set_tests_properties(purr_box3d_mover PROPERTIES TIMEOUT 120)

# Characters and round ground: rocks and a log too steep to walk on stop them, a stone under the step offset and a dome don't
purr_add_game(purr_box3d_rocks SOURCES box3d/bridge.c box3d/test/rocks.purr NAME rocks PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/rocks_test.c)
target_include_directories(purr_box3d_rocks PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_rocks PRIVATE purr_box3d)
add_test(NAME purr_box3d_rocks COMMAND purr_box3d_rocks)

# Characters in corridors and doors hardly wider or higher than they are: what they fit through they go through
purr_add_game(purr_box3d_tight SOURCES box3d/bridge.c box3d/test/tight.purr NAME tight PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/tight_test.c)
target_include_directories(purr_box3d_tight PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_tight PRIVATE purr_box3d)
add_test(NAME purr_box3d_tight COMMAND purr_box3d_tight)

# Characters and curbs: one over the step offset stops them, also where their round bottom would slide up its edge
purr_add_game(purr_box3d_curbs SOURCES box3d/bridge.c box3d/test/curbs.purr NAME curbs PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/curbs_test.c)
target_include_directories(purr_box3d_curbs PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_curbs PRIVATE purr_box3d)
add_test(NAME purr_box3d_curbs COMMAND purr_box3d_curbs)

# Characters as Unreal's, in centimeters and with z up: over a pipe no higher than their step
purr_add_game(purr_box3d_centimeters SOURCES box3d/bridge.c box3d/test/centimeters.purr NAME centimeters PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/centimeters_test.c)
target_include_directories(purr_box3d_centimeters PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_centimeters PRIVATE purr_box3d)
add_test(NAME purr_box3d_centimeters COMMAND purr_box3d_centimeters)

# Characters with no CollisionFilter, off and letting bodies through, and on again (box3d/test/characters_test.c)
purr_add_game(purr_box3d_characters SOURCES box3d/bridge.c box3d/test/characters.purr NAME characters PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/characters_test.c)
target_include_directories(purr_box3d_characters PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_characters PRIVATE purr_box3d)
add_test(NAME purr_box3d_characters COMMAND purr_box3d_characters)
set_tests_properties(purr_box3d_characters PROPERTIES TIMEOUT 120)

# Shapes sized again at the scale their entity is spawned at (MadeAt)
purr_add_game(purr_box3d_scaled SOURCES box3d/bridge.c box3d/test/scaled.purr NAME scaled PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/scaled_test.c)
target_include_directories(purr_box3d_scaled PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_scaled PRIVATE purr_box3d)
add_test(NAME purr_box3d_scaled COMMAND purr_box3d_scaled)
set_tests_properties(purr_box3d_scaled PROPERTIES TIMEOUT 120)

# ...and as it changes in the match (FollowsScale)
purr_add_game(purr_box3d_resized SOURCES box3d/bridge.c box3d/test/resized.purr NAME resized PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/resized_test.c)
target_include_directories(purr_box3d_resized PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_resized PRIVATE purr_box3d)
add_test(NAME purr_box3d_resized COMMAND purr_box3d_resized)
set_tests_properties(purr_box3d_resized PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_sweeps SOURCES box3d/bridge.c box3d/test/sweeps.purr NAME sweeps PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/sweeps_test.c)
target_include_directories(purr_box3d_sweeps PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_sweeps PRIVATE purr_box3d)
add_test(NAME purr_box3d_sweeps COMMAND purr_box3d_sweeps)

purr_add_game(purr_box3d_explosions SOURCES box3d/bridge.c box3d/test/explosions.purr NAME explosions PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/explosions_test.c)
target_include_directories(purr_box3d_explosions PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_explosions PRIVATE purr_box3d)
add_test(NAME purr_box3d_explosions COMMAND purr_box3d_explosions)
set_tests_properties(purr_box3d_explosions PROPERTIES TIMEOUT 120)

# Joints that break (Breakable, Unity's Break Force and Break Torque): by force, by torque, by a push, a spring's, one
# made breakable later, a limit that isn't a number; JointBroke heard while the joint is there; the same breaks from a
# snapshot and on the tick's threads; and the same game joined between two breaks (unity-joints)
purr_add_game(purr_box3d_breaks SOURCES box3d/bridge.c box3d/test/breaks.purr NAME breaks PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/breaks_test.c)
target_include_directories(purr_box3d_breaks PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_breaks PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_breaks PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_breaks PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_breaks COMMAND purr_box3d_breaks)
set_tests_properties(purr_box3d_breaks PROPERTIES TIMEOUT 120)

# What a joint says it holds, against the weight and the torque each kind of joint holds a box at rest by; which of it breaks
# one of Unity's; and how hard a wheel's motor turns it
purr_add_game(purr_box3d_holds SOURCES box3d/bridge.c box3d/test/holds.purr NAME holds PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/holds_test.c)
target_include_directories(purr_box3d_holds PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_holds PRIVATE purr_box3d)
add_test(NAME purr_box3d_holds COMMAND purr_box3d_holds)
set_tests_properties(purr_box3d_holds PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_breaks_join SOURCES box3d/bridge.c box3d/test/breaks.purr NAME breaks PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_breaks_join PRIVATE BOX3D_JOIN_HEADER="breaks.h")
target_link_libraries(purr_box3d_breaks_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_breaks_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_breaks_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_breaks_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")
set_tests_properties(purr_box3d_breaks_join PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_targets_join SOURCES box3d/bridge.c box3d/test/targets.purr NAME targets PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_targets_join PRIVATE BOX3D_JOIN_HEADER="targets.h")
target_link_libraries(purr_box3d_targets_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_targets_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_targets_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_targets_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")
set_tests_properties(purr_box3d_targets_join PROPERTIES TIMEOUT 120)

# Bodies out of the world while their entity has Off (Unity's object turned off): out and moved by nothing, found by
# no query, parted; back where their component says with its speeds, touching again; beside BodySettings and a Target;
# a match set back to a snapshot with bodies out the same tick by tick; and the same game joined while bodies are out
purr_add_game(purr_box3d_off SOURCES box3d/bridge.c box3d/test/off.purr NAME offs PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/off_test.c)
target_include_directories(purr_box3d_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_off PRIVATE purr_box3d)
if(TARGET purr_platform)
    # Its bodies going out and back beside steps shared out on the tick's threads
    target_compile_definitions(purr_box3d_off PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_off PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_off COMMAND purr_box3d_off)
set_tests_properties(purr_box3d_off PROPERTIES TIMEOUT 120)

# Bodies damped once a step, beside what Unity did with the same (Physics.dampOnce)
purr_add_game(purr_box3d_damping SOURCES box3d/bridge.c box3d/test/damping.purr NAME damping PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/damping_test.c)
target_include_directories(purr_box3d_damping PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_damping PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_damping PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_damping PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_damping COMMAND purr_box3d_damping)
set_tests_properties(purr_box3d_damping PROPERTIES TIMEOUT 120)

# Bodies going out and back every tick beside joints C's world is told of in the same ticks, on one thread and with
# the steps shared out on the tick's threads: TurnOff and SynchronizeJoints one after the other
purr_add_game(purr_box3d_off_threads SOURCES box3d/bridge.c box3d/test/off_threads.purr NAME offthreads PACKAGES Box3D
    box3d/box3d.purr HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/off_threads_test.c)
target_include_directories(purr_box3d_off_threads PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_off_threads PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_off_threads PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_off_threads PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_off_threads COMMAND purr_box3d_off_threads)
set_tests_properties(purr_box3d_off_threads PROPERTIES TIMEOUT 120)

# Three hundred of each kind that look (every hit of a ray), feel (of a swept shape) and touch (an overlap), and write
# what they meet into text and lists of their own as they move, on one thread and on the tick's threads
purr_add_game(purr_box3d_seers SOURCES box3d/bridge.c box3d/test/seers.purr NAME seers PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/seers_test.c)
target_include_directories(purr_box3d_seers PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_seers PRIVATE purr_box3d)
if(TARGET purr_platform)
    target_compile_definitions(purr_box3d_seers PRIVATE BOX3D_TEST_JOBS)
    target_link_libraries(purr_box3d_seers PRIVATE purr_platform)
endif()
add_test(NAME purr_box3d_seers COMMAND purr_box3d_seers)
set_tests_properties(purr_box3d_seers PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_off_join SOURCES box3d/bridge.c box3d/test/off.purr NAME offs PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_off_join PRIVATE BOX3D_JOIN_HEADER="offs.h")
target_link_libraries(purr_box3d_off_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_off_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_off_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_off_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")
set_tests_properties(purr_box3d_off_join PROPERTIES TIMEOUT 120)

purr_add_game(purr_box3d_shapes_join SOURCES box3d/bridge.c box3d/test/shapes.purr NAME shapes PACKAGES Box3D box3d/box3d.purr
    HOST box3d/test/join_test.c)
target_compile_definitions(purr_box3d_shapes_join PRIVATE BOX3D_JOIN_HEADER="shapes.h")
target_link_libraries(purr_box3d_shapes_join PRIVATE purr_box3d)
add_test(NAME purr_box3d_shapes_join
    COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=$<TARGET_FILE:purr_box3d_shapes_join>"
        "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/box3d_shapes_join"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/box3d/test/join.cmake")
set_tests_properties(purr_box3d_shapes_join PROPERTIES TIMEOUT 120)

# A client's actual confirmed frame -> sampled input -> server's historical hit,
# with server ticks, each client's updates and presentation paced independently.
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_rewind_network
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/rewind_network.purr
        NAME rewind_network PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/rewind_network_test.c)
    target_include_directories(purr_box${dimension}d_rewind_network PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_box${dimension}d_rewind_network PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_rewind_network COMMAND purr_box${dimension}d_rewind_network)
    set_tests_properties(purr_box${dimension}d_rewind_network PROPERTIES TIMEOUT 120)
endforeach()
# predictionRange: a client's predicted ticks hold what's far from its player
# in the physics world, where the server last confirmed it.
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_predict_near
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/predict_near.purr
        NAME predict_near PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/predict_near_test.c)
    target_include_directories(purr_box${dimension}d_predict_near PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_predict_near PRIVATE PREDICT_NEAR_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_predict_near PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_predict_near COMMAND purr_box${dimension}d_predict_near)
    set_tests_properties(purr_box${dimension}d_predict_near PROPERTIES TIMEOUT 120)
endforeach()

# A game's filter asks the physics whom a thing sees, of the confirmed world a client predicts from.
foreach(dimension 2 3)
    foreach(near IN ITEMS PLAIN RANGE)
        string(TOLOWER "purr_box${dimension}d_predict_seen_${near}" test)
        purr_add_game(${test}
            SOURCES box${dimension}d/bridge.c test/predict_seen.purr
            NAME predict_seen DEFINES IN_${dimension}D ${near} PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/predict_seen_test.c)
        target_include_directories(${test} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${test} PRIVATE PREDICT_SEEN_${dimension}D=1)
        target_link_libraries(${test} PRIVATE purr_box${dimension}d)
        add_test(NAME ${test} COMMAND ${test})
        set_tests_properties(${test} PROPERTIES TIMEOUT 120)
    endforeach()
endforeach()

# ...and go as the match does on belts and among shapes that say how they mix, near ones and far.
foreach(dimension 2 3)
    foreach(near IN ITEMS RANGE OWNED)
        string(TOLOWER "purr_box${dimension}d_near_surfaces_${near}" test)
        purr_add_game(${test}
            SOURCES box${dimension}d/bridge.c test/near_surfaces.purr
            NAME near_surfaces DEFINES IN_${dimension}D ${near} PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/near_surfaces_test.c)
        target_include_directories(${test} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${test} PRIVATE NEAR_SURFACES_${dimension}D=1 OWNED=$<STREQUAL:${near},OWNED>)
        target_link_libraries(${test} PRIVATE purr_box${dimension}d)
        add_test(NAME ${test} COMMAND ${test})
        set_tests_properties(${test} PROPERTIES TIMEOUT 120)
    endforeach()
endforeach()

# ...and a predicted body keeps what it's made of that is another entity's: a shape, or a car's wheels.
foreach(dimension 2 3)
    set(test purr_box${dimension}d_near_parts)
    purr_add_game(${test}
        SOURCES box${dimension}d/bridge.c test/near_parts.purr
        NAME near_parts DEFINES IN_${dimension}D PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/near_parts_test.c)
    target_include_directories(${test} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${test} PRIVATE NEAR_PARTS_${dimension}D=1)
    target_link_libraries(${test} PRIVATE purr_box${dimension}d)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 120)
endforeach()

# ...and keep their predicted ticks, whatever moved far away: also with lists and text in the same heap.
foreach(dimension 2 3)
    foreach(lists "" _LISTS)
        string(TOLOWER "purr_box${dimension}d_predict_kept${lists}" test)
        purr_add_game(${test}
            SOURCES box${dimension}d/bridge.c test/predict_kept.purr
            NAME predict_kept DEFINES IN_${dimension}D WITH${lists} PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/predict_kept_test.c)
        target_include_directories(${test} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${test} PRIVATE PREDICT_KEPT_${dimension}D=1 $<$<BOOL:${lists}>:PREDICT_KEPT_LISTS=1>)
        target_link_libraries(${test} PRIVATE purr_box${dimension}d)
        add_test(NAME ${test} COMMAND ${test})
        set_tests_properties(${test} PROPERTIES TIMEOUT 120)
    endforeach()
endforeach()

# Which bodies a hold holds, on Box2D and Box3D alone.
foreach(dimension 2 3)
    add_executable(purr_box${dimension}d_hold "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/hold_test.c)
    target_include_directories(purr_box${dimension}d_hold PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_include_directories(purr_box${dimension}d_hold SYSTEM PRIVATE box${dimension}d/box${dimension}d/src)
    target_compile_definitions(purr_box${dimension}d_hold PRIVATE HOLD_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_hold PRIVATE purr purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_hold COMMAND purr_box${dimension}d_hold)
    set_tests_properties(purr_box${dimension}d_hold PROPERTIES TIMEOUT 120)
endforeach()

# In a Unity project: each package's Purr for one (its unity.json's "source", which purr compiles there as a source of
# the package's own: compiler/cli/unity_mapping.c), taken from the file as it is and built into a game with bodies on
# entities that have a Transform, as a GameObject's has. A Transform is where its body is in the tick that moved it
# (test/unity_test.c): the order that takes is purr_cli_unity_physics's to hold, and this is what the order is for.
foreach(dimension 2 3)
    set(unity_json "${CMAKE_CURRENT_SOURCE_DIR}/box${dimension}d/unity.json")
    set(unity_glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${unity_json}")
    file(READ "${unity_json}" unity_rules)
    string(JSON unity_lines LENGTH "${unity_rules}" source)
    set(unity_text "// From packages/box${dimension}d/unity.json: the package's Purr for a Unity project\n")
    math(EXPR unity_last "${unity_lines} - 1")
    foreach(unity_line RANGE ${unity_last})
        string(JSON unity_said GET "${unity_rules}" source ${unity_line})
        string(APPEND unity_text "${unity_said}\n")
    endforeach()
    # Written when it changed alone, so a configure that changed nothing compiles nothing again
    set(unity_was "")
    if(EXISTS "${unity_glue}")
        file(READ "${unity_glue}" unity_was)
    endif()
    if(NOT unity_was STREQUAL unity_text)
        file(WRITE "${unity_glue}" "${unity_text}")
    endif()
    purr_add_game(purr_box${dimension}d_unity
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity.purr
        NAME unity PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr "${unity_glue}"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_test.c)
    target_include_directories(purr_box${dimension}d_unity PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity COMMAND purr_box${dimension}d_unity)
    set_tests_properties(purr_box${dimension}d_unity PROPERTIES TIMEOUT 120)
endforeach()
# ...and in one whose code looks at bodies it has just spawned, and moves them (box3d/test/unity_made.purr and box2d's)
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_unity_made
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_made.purr
        NAME unity_made PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_made_test.c)
    target_include_directories(purr_box${dimension}d_unity_made PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_made PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_made PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_made COMMAND purr_box${dimension}d_unity_made)
endforeach()
# ...and one written in Unity's C#, which sets a Rigidbody right after its Instantiate (compiler/csharp/tests/
# identity-spawned-bodies and identity-spawned-bodies2d, whose .purr.expected this is)
foreach(dimension 2 3)
    set(made_csharp identity-spawned-bodies)
    if(dimension EQUAL 2)
        set(made_csharp identity-spawned-bodies2d)
    endif()
    set(made_from "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/${made_csharp}")
    set(made_to "${CMAKE_CURRENT_BINARY_DIR}/unity_made_csharp/box${dimension}d")
    configure_file("${made_from}/${made_csharp}.purr.expected" "${made_to}/game.purr" COPYONLY)
    configure_file("${made_from}/objects.tprefab" "${made_to}/objects.tprefab" COPYONLY)
    purr_add_game(purr_box${dimension}d_unity_made_csharp
        SOURCES box${dimension}d/bridge.c "${made_to}/game.purr" "${made_to}/objects.tprefab"
            "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/identity_purr_joints2d_run_scene.purr"
        NAME game PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_made_csharp_test.c)
    target_include_directories(purr_box${dimension}d_unity_made_csharp PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_made_csharp PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_made_csharp PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_made_csharp COMMAND purr_box${dimension}d_unity_made_csharp)
endforeach()
# ...and four more of Unity's C#: one that reads and calls an object it has just spawned (compiler/csharp/tests/
# identity-made-uses), one that does so with a component it has just added (identity-added-uses), and one whose prefabs
# are held by a body, a collider or an agent of theirs (identity-part-prefabs). And one that says how fast bodies may spin
# (identity-top-spin)
foreach(made made_uses added_uses part_prefabs top_spin)
    string(REPLACE "_" "-" made_csharp "identity-${made}")
    set(made_from "${PROJECT_SOURCE_DIR}/compiler/csharp/tests/${made_csharp}")
    set(made_to "${CMAKE_CURRENT_BINARY_DIR}/unity_made_csharp/${made}")
    configure_file("${made_from}/${made_csharp}.purr.expected" "${made_to}/game.purr" COPYONLY)
    configure_file("${made_from}/objects.tprefab" "${made_to}/objects.tprefab" COPYONLY)
    set(made_project "")
    if(made STREQUAL "top_spin")
        set(made_project test/unity_top_spin_project.purr) # Project Settings > Physics and Physics 2D
    endif()
    purr_add_game(purr_unity_${made}
        SOURCES box3d/bridge.c box2d/bridge.c "${made_to}/game.purr" "${made_to}/objects.tprefab" ${made_project}
            "${PROJECT_SOURCE_DIR}/compiler/tests/e2e/identity_purr_joints2d_run_scene.purr"
        NAME game
        PACKAGES Box3D box3d/box3d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.purr"
            Box2D box2d/box2d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box2D.purr"
            Navigation navigation/navigation.purr navigation/walker.purr navigation/avoidance.purr navigation/agent.purr navigation/cut.purr navigation/obstacle.purr Geometry geometry/geometry.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_${made}_test.c)
    target_include_directories(purr_unity_${made} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(purr_unity_${made} PRIVATE purr_box3d purr_box2d)
    add_test(NAME purr_unity_${made} COMMAND purr_unity_${made})
endforeach()
# Unreal's bodies on what they're attached to, let go of, and put somewhere with it, characters on what moves, damping, and how
# fast one spins at most: some of compiler/unreal/tests, as the Purr their C++ becomes (test/unreal_log_test.c)
foreach(scene attached lets-go rides rides-attached rides-jumps damping top-spin)
    string(REPLACE "-" "_" name "${scene}")
    set(by_actor 1)
    if(scene STREQUAL "attached" OR scene STREQUAL "lets-go")
        set(by_actor 0)
    endif()
    set(warnings "")
    file(STRINGS "${PROJECT_SOURCE_DIR}/compiler/unreal/tests/${scene}/expected.purr" resizes REGEX "^system UnrealResizeWheels")
    if(resizes) # It gives an Actor another scale, and has no wheels
        set(warnings WARNINGS "system 'UnrealResizeWheels' never runs" "event handler 'UnrealRescaleWheels' never runs")
    endif()
    set(scene_from "${PROJECT_SOURCE_DIR}/compiler/unreal/tests/${scene}")
    set(scene_to "${CMAKE_CURRENT_BINARY_DIR}/unreal_scenes/${name}")
    configure_file("${scene_from}/expected.purr" "${scene_to}/game.purr" COPYONLY)
    configure_file("${scene_from}/rig.purr" "${scene_to}/rig.purr" COPYONLY)
    # Its lines as C's strings, as a test on the web has no files
    configure_file("${scene_from}/expected.log" "${scene_to}/expected.log" COPYONLY)
    file(READ "${scene_to}/expected.log" scene_log)
    string(REGEX REPLACE "\r|\n+$" "" scene_log "${scene_log}")
    string(REGEX REPLACE "([\\\"])" "\\\\\\1" scene_log "${scene_log}")
    string(REPLACE "\n" "\",\n\"" scene_log "${scene_log}")
    file(CONFIGURE OUTPUT "${scene_to}/expected.inc" CONTENT "\"\${scene_log}\",\n")
    purr_add_game(purr_unreal_${name} SOURCES box3d/bridge.c "${scene_to}/game.purr" "${scene_to}/rig.purr"
        NAME ${name} PACKAGES Box3D box3d/box3d.purr HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unreal_log_test.c ${warnings})
    target_include_directories(purr_unreal_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_unreal_${name} PRIVATE UNREAL_GAME="${name}.h" UNREAL_LOG="${scene_to}/expected.inc" UNREAL_BY_ACTOR=${by_actor})
    target_link_libraries(purr_unreal_${name} PRIVATE purr_box3d)
    add_test(NAME purr_unreal_${name} COMMAND purr_unreal_${name})
endforeach()
# ...and in a game with bodies under bodies, each of which goes its own way (box3d/test/unity_nested.purr and box2d's)
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_unity_nested
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_nested.purr
        NAME unity_nested PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_nested_test.c)
    target_include_directories(purr_box${dimension}d_unity_nested PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_nested PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_nested PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_nested COMMAND purr_box${dimension}d_unity_nested)
endforeach()
# ...and in one that asks where a body's weight is in the tick it's made in (box3d/test/unity_weighs.purr and box2d's)
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_unity_weighs
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_weighs.purr
        NAME unity_weighs PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_weighs_test.c)
    target_include_directories(purr_box${dimension}d_unity_weighs PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_weighs PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_weighs PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_weighs COMMAND purr_box${dimension}d_unity_weighs)
endforeach()

# What a game whose code sets its colliders' own sizes has of unity.json, for the suites that run one
# (compiler/tests, identity_sizes_run): "partsMovedSource" and "partsSizedSource", and in 2D its "partsOffsetSource"
foreach(dimension 2 3)
    set(sized_glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.sized.purr")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/box${dimension}d/unity.json" sized_rules)
    set(sized_text "// From packages/box${dimension}d/unity.json: what a game whose code sizes colliders has besides\n")
    set(sized_keys partsMovedSource partsSizedSource)
    if(dimension EQUAL 2)
        set(sized_keys partsMovedSource partsOffsetSource partsSizedSource)
    endif()
    foreach(sized_key IN LISTS sized_keys)
        string(JSON sized_lines LENGTH "${sized_rules}" ${sized_key})
        math(EXPR sized_last "${sized_lines} - 1")
        foreach(sized_line RANGE ${sized_last})
            string(JSON sized_said GET "${sized_rules}" ${sized_key} ${sized_line})
            string(APPEND sized_text "${sized_said}\n")
        endforeach()
    endforeach()
    set(sized_was "")
    if(EXISTS "${sized_glue}")
        file(READ "${sized_glue}" sized_was)
    endif()
    if(NOT sized_was STREQUAL sized_text)
        file(WRITE "${sized_glue}" "${sized_text}")
    endif()
endforeach()
# ...and in a game whose code moves objects with physics on them by their Transforms (box3d/test/unity_moved.purr and
# box2d's), with what unity.json adds to one besides: its "movedSource" and "partsMovedSource"; and its "boneSource", for
# the animator's (bones_moved, bones_2d)
foreach(dimension 2 3)
    set(moved_glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.moved.purr")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/box${dimension}d/unity.json" moved_rules)
    set(moved_text "// From packages/box${dimension}d/unity.json: what a game whose code moves Transforms has besides\n")
    string(APPEND moved_text "#if PACKAGE_NAMED_AtBone // (the bake says it where it has one: unity_physics.inc, parts_glue)\n#define BODIES_ON_BONES\n#endif\n")
    foreach(moved_key movedSource partsMovedSource boneSource)
        string(JSON moved_lines LENGTH "${moved_rules}" ${moved_key})
        math(EXPR moved_last "${moved_lines} - 1")
        foreach(moved_line RANGE ${moved_last})
            string(JSON moved_said GET "${moved_rules}" ${moved_key} ${moved_line})
            string(APPEND moved_text "${moved_said}\n")
        endforeach()
    endforeach()
    set(moved_was "")
    if(EXISTS "${moved_glue}")
        file(READ "${moved_glue}" moved_was)
    endif()
    if(NOT moved_was STREQUAL moved_text)
        file(WRITE "${moved_glue}" "${moved_text}")
    endif()
    purr_add_game(purr_box${dimension}d_unity_moved
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_moved.purr
        NAME unity_moved PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr" "${moved_glue}"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_moved_test.c)
    target_include_directories(purr_box${dimension}d_unity_moved PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_moved PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_moved PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_moved COMMAND purr_box${dimension}d_unity_moved)
    set_tests_properties(purr_box${dimension}d_unity_moved PROPERTIES TIMEOUT 120)
    # ...and one with bodies and colliders under objects whose scales flip (unity_flipped.purr)
    purr_add_game(purr_box${dimension}d_unity_flipped
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_flipped.purr
        NAME unity_flipped PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr" "${moved_glue}"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_flipped_test.c)
    target_include_directories(purr_box${dimension}d_unity_flipped PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_flipped PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_flipped PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_flipped COMMAND purr_box${dimension}d_unity_flipped)
    # ...and one whose code moves what bodies of every kind are under (unity_carried.purr)
    purr_add_game(purr_box${dimension}d_unity_carried
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_carried.purr
        NAME unity_carried PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr" "${moved_glue}"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_carried_test.c)
    target_include_directories(purr_box${dimension}d_unity_carried PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_carried PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_carried PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_carried COMMAND purr_box${dimension}d_unity_carried)
    set_tests_properties(purr_box${dimension}d_unity_carried PROPERTIES TIMEOUT 120)
    # ...and one whose code turns off objects under Rigidbodies too, some of them sized (unity_parts_off.purr)
    purr_add_game(purr_box${dimension}d_unity_parts_off
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/unity_parts_off.purr
        NAME unity_parts_off PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
            "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr" "${moved_glue}"
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/unity_parts_off_test.c)
    target_include_directories(purr_box${dimension}d_unity_parts_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_unity_parts_off PRIVATE UNITY_GLUE_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_unity_parts_off PRIVATE purr_box${dimension}d)
    add_test(NAME purr_box${dimension}d_unity_parts_off COMMAND purr_box${dimension}d_unity_parts_off)
    set_tests_properties(purr_box${dimension}d_unity_parts_off PROPERTIES TIMEOUT 120)
endforeach()
# ...and a joint to the world, in a player's world of a game that hides something (box2d/test/unity_joined.purr and
# box3d's) and in a sharded one (unity_shards.purr): its body goes where its Transform is once
foreach(dimension 2 3)
    foreach(joined unity_joined unity_shards)
        string(TOUPPER "${joined}" joined_define)
        purr_add_game(purr_box${dimension}d_${joined}
            SOURCES box${dimension}d/bridge.c box${dimension}d/test/${joined}.purr
            NAME ${joined} PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
                "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/${joined}_test.c)
        target_include_directories(purr_box${dimension}d_${joined} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(purr_box${dimension}d_${joined} PRIVATE ${joined_define}_${dimension}D=1)
        target_link_libraries(purr_box${dimension}d_${joined} PRIVATE purr_box${dimension}d)
        add_test(NAME purr_box${dimension}d_${joined} COMMAND purr_box${dimension}d_${joined})
    endforeach()
endforeach()
# ...and a static 2D body on an object that is off, slid by its Transform and turned on (box2d/test/unity_off.purr):
# the glue's StaticAtTransform and the package's Off together
purr_add_game(purr_box2d_unity_off
    SOURCES box2d/bridge.c box2d/test/unity_off.purr
    NAME unity_off PACKAGES Box2D box2d/box2d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box2D.purr"
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/unity_off_test.c)
target_include_directories(purr_box2d_unity_off PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_unity_off PRIVATE purr_box2d)
add_test(NAME purr_box2d_unity_off COMMAND purr_box2d_unity_off)
# ...and in a game whose code sets the match's time scale
include("${CMAKE_CURRENT_SOURCE_DIR}/test/time_scale.cmake")

# A level's scenery: what never moves is left alone, tick after tick, and a match comes out as it does with every run
# of rows gone through every tick, whatever code does to a piece of it and wherever the match is set back to
# (test/scenery_test.c, each package's kept.inc). And what 10,000 pieces of it cost.
foreach(dimension 2 3)
    purr_add_game(purr_box${dimension}d_scenery
        SOURCES box${dimension}d/bridge.c box${dimension}d/test/scenery.purr
        NAME scenery PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr
        HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/scenery_test.c)
    target_include_directories(purr_box${dimension}d_scenery PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(purr_box${dimension}d_scenery PRIVATE SCENERY_${dimension}D=1)
    target_link_libraries(purr_box${dimension}d_scenery PRIVATE purr_box${dimension}d)
    if(TARGET purr_platform)
        # Its ticks on the machine's threads too, for what they take
        target_compile_definitions(purr_box${dimension}d_scenery PRIVATE SCENERY_TEST_JOBS)
        target_link_libraries(purr_box${dimension}d_scenery PRIVATE purr_platform)
    endif()
    add_test(NAME purr_box${dimension}d_scenery COMMAND purr_box${dimension}d_scenery)
    set_tests_properties(purr_box${dimension}d_scenery PROPERTIES TIMEOUT 300)
endforeach()

# ...and a level whose pieces are of different components, as a scene's are, natively and as a Unity project's
# (test/walls_test.c)
foreach(dimension 2 3)
    foreach(unity "" _unity)
        set(walls purr_box${dimension}d_walls${unity})
        set(glue "")
        if(unity)
            set(glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.purr"
                "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box${dimension}D.moved.purr")
        endif()
        purr_add_game(${walls} SOURCES box${dimension}d/bridge.c box${dimension}d/test/walls.purr
            NAME walls PACKAGES Box${dimension}D box${dimension}d/box${dimension}d.purr ${glue}
            HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/walls_test.c)
        target_include_directories(${walls} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
        target_compile_definitions(${walls} PRIVATE WALLS_${dimension}D=1)
        target_link_libraries(${walls} PRIVATE purr_box${dimension}d)
        add_test(NAME ${walls} COMMAND ${walls})
        set_tests_properties(${walls} PROPERTIES TIMEOUT 300)
    endforeach()
endforeach()

# ...and as an Unreal project's simulated Actors, whose bodies all have a Target (its scenery is plain bodies): the systems
# between an Actor and its body, as its front end writes them for a level that attaches Actors (compiler/unreal/lower.c),
# from what its own test holds it to
set(unreal_golden "${PROJECT_SOURCE_DIR}/compiler/unreal/tests/made/expected.purr")
set(unreal_glue "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unreal.Box3D.purr")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${unreal_golden}")
file(READ "${unreal_golden}" unreal_text)
set(unreal_whole "${unreal_text}")
string(FIND "${unreal_text}" "// One that code moved is put there" unreal_from)
string(FIND "${unreal_text}" "system UnrealFromBodyOn(" unreal_last)
if(unreal_from EQUAL -1 OR unreal_last LESS unreal_from)
    message(FATAL_ERROR "${unreal_golden} no longer has UnrealToBody, UnrealFromBody and UnrealFromBodyOn one after another: take them from where they are")
endif()
string(SUBSTRING "${unreal_text}" ${unreal_last} -1 unreal_rest)
string(FIND "${unreal_rest}" "\n}\n" unreal_end)
math(EXPR unreal_length "${unreal_last} - ${unreal_from} + ${unreal_end} + 3")
string(SUBSTRING "${unreal_text}" ${unreal_from} ${unreal_length} unreal_text)
string(PREPEND unreal_text "// From compiler/unreal/tests/made/expected.purr: what Unreal's front end writes beside a project's bodies\n")
# ...with the turns they go by under a parent, which the file has last
string(FIND "${unreal_whole}" "quaternion UnrealMirrored(" unreal_from)
string(FIND "${unreal_whole}" "quaternion UnrealTurnedUnder(" unreal_last)
if(unreal_from EQUAL -1 OR unreal_last LESS unreal_from)
    message(FATAL_ERROR "${unreal_golden} no longer has UnrealMirrored, UnrealTurned and UnrealTurnedUnder one after another: take them from where they are")
endif()
string(SUBSTRING "${unreal_whole}" ${unreal_last} -1 unreal_rest)
string(FIND "${unreal_rest}" "\n" unreal_end)
math(EXPR unreal_length "${unreal_last} - ${unreal_from} + ${unreal_end} + 1")
string(SUBSTRING "${unreal_whole}" ${unreal_from} ${unreal_length} unreal_turns)
string(APPEND unreal_text "\n${unreal_turns}")
file(CONFIGURE OUTPUT "${unreal_glue}" CONTENT "@unreal_text@" @ONLY) # (Written when it changed alone)
purr_add_game(purr_box3d_walls_unreal SOURCES box3d/bridge.c box3d/test/walls.purr "${unreal_glue}"
    NAME walls PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" test/walls_test.c)
target_include_directories(purr_box3d_walls_unreal PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_compile_definitions(purr_box3d_walls_unreal PRIVATE WALLS_3D=1 WALLS_UNREAL=1)
target_link_libraries(purr_box3d_walls_unreal PRIVATE purr_box3d)
add_test(NAME purr_box3d_walls_unreal COMMAND purr_box3d_walls_unreal)
set_tests_properties(purr_box3d_walls_unreal PROPERTIES TIMEOUT 300)

# A level's static bodies left alone while nothing writes them: a match comes out as it does with each looked at in every
# tick, whatever is done to one, and what code writes into one is there at once
purr_add_game(purr_box3d_walls_changed SOURCES box3d/bridge.c box3d/test/walls_changed.purr NAME walls_changed PACKAGES Box3D box3d/box3d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box3d/test/walls_changed_test.c)
target_include_directories(purr_box3d_walls_changed PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box3d_walls_changed PRIVATE purr_box3d)
add_test(NAME purr_box3d_walls_changed COMMAND purr_box3d_walls_changed)
set_tests_properties(purr_box3d_walls_changed PROPERTIES TIMEOUT 300)

# The same of Box2D's capsules, polygons, segments and chains, which are looked at where their rows were written:
# a match comes out as it does with every one looked at every tick, and as it did before any was left alone
# (box2d/test/shapes_test.c, box2d/others.inc)
purr_add_game(purr_box2d_shapes SOURCES box2d/bridge.c box2d/test/shapes.purr NAME shapes PACKAGES Box2D box2d/box2d.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" box2d/test/shapes_test.c)
target_include_directories(purr_box2d_shapes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_box2d_shapes PRIVATE purr_box2d)
add_test(NAME purr_box2d_shapes COMMAND purr_box2d_shapes)
set_tests_properties(purr_box2d_shapes PROPERTIES TIMEOUT 300)

# The animator with both physics packages beside it: root motion on every type of body, and shapes on bones
purr_add_game(purr_animator_bodies SOURCES box2d/bridge.c box3d/bridge.c animator/animator_bridge.c animator/test/bodies.purr NAME bodies
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Animator animator/animator.purr animator/bones.purr animator/posed.purr animator/root_motion.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/bodies_test.c)
target_include_directories(purr_animator_bodies PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_bodies PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_animator_bodies COMMAND purr_animator_bodies)
# ...and root motion under objects that are scaled and flipped, as a Unity project's has it, with Box3D's glue for one
purr_add_game(purr_animator_root_apart SOURCES box3d/bridge.c animator/animator_bridge.c animator/test/root_apart.purr NAME root_apart
    PACKAGES Box3D box3d/box3d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.purr" Animator animator/animator.purr animator/bones.purr animator/posed.purr animator/root_motion.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/root_apart_test.c)
target_include_directories(purr_animator_root_apart PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_root_apart PRIVATE purr_box3d)
add_test(NAME purr_animator_root_apart COMMAND purr_animator_root_apart)
# ...and on bodies whose object something above it sizes, which an engine's bake marks
purr_add_game(purr_animator_bodies_sized SOURCES box2d/bridge.c box3d/bridge.c animator/animator_bridge.c animator/test/bodies_sized.purr NAME bodies_sized
    PACKAGES Box2D box2d/box2d.purr Box3D box3d/box3d.purr Animator animator/animator.purr animator/bones.purr animator/posed.purr animator/root_motion.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/bodies_sized_test.c)
target_include_directories(purr_animator_bodies_sized PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_bodies_sized PRIVATE purr_box2d purr_box3d)
add_test(NAME purr_animator_bodies_sized COMMAND purr_animator_bodies_sized)
# ...and shapes on the bones of an animator whose object a Unity project's code moves and sizes, with Box3D's glue for one
purr_add_game(purr_animator_bones_moved SOURCES box3d/bridge.c animator/animator_bridge.c animator/test/bones_moved.purr NAME bones_moved
    PACKAGES Box3D box3d/box3d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.purr" "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.moved.purr"
        Animator animator/animator.purr animator/bones.purr animator/posed.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/bones_moved_test.c)
target_include_directories(purr_animator_bones_moved PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_bones_moved PRIVATE purr_box3d)
add_test(NAME purr_animator_bones_moved COMMAND purr_animator_bones_moved)
# ...and bones code moves after the animator's step, in what the tick hits and what a machine shows
purr_add_game(purr_animator_bones_set SOURCES box3d/bridge.c animator/animator_bridge.c animator/test/bones_set.purr NAME bones_set
    PACKAGES Box3D box3d/box3d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.purr" "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.moved.purr"
        Animator animator/animator.purr animator/bones.purr animator/posed.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/bones_set_test.c)
target_include_directories(purr_animator_bones_set PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_bones_set PRIVATE purr_box3d)
add_test(NAME purr_animator_bones_set COMMAND purr_animator_bones_set)
# ...and 2D colliders on bones, which Box2D's glue for one moves
purr_add_game(purr_animator_bones_2d SOURCES box2d/bridge.c animator/animator_bridge.c animator/test/bones_2d.purr NAME bones_2d
    PACKAGES Box2D box2d/box2d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box2D.purr" "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box2D.moved.purr"
        Animator animator/animator.purr animator/bones.purr animator/posed.purr animator/root_motion.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/bones_2d_test.c)
target_include_directories(purr_animator_bones_2d PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_bones_2d PRIVATE purr_box2d)
add_test(NAME purr_animator_bones_2d COMMAND purr_animator_bones_2d)
# ...and shapes whose own size it sets
purr_add_game(purr_animator_bones_sized SOURCES box3d/bridge.c animator/animator_bridge.c animator/test/bones_sized.purr NAME bones_sized
    PACKAGES Box3D box3d/box3d.purr "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.purr" "${CMAKE_CURRENT_BINARY_DIR}/unity_glue/Unity.Box3D.sized.purr"
        Animator animator/animator.purr animator/bones.purr animator/posed.purr
    HOST "${PROJECT_SOURCE_DIR}/tests/test_main.c" animator/test/bones_sized_test.c)
target_include_directories(purr_animator_bones_sized PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(purr_animator_bones_sized PRIVATE purr_box3d)
add_test(NAME purr_animator_bones_sized COMMAND purr_animator_bones_sized)

# The games here whose C takes the sanitize preset's compiler half a minute or more (cmake/Purr.cmake)
purr_long_test_games(
    UNOPTIMIZED
        purr_animator_bodies purr_animator_bones_2d purr_animator_bones_moved purr_animator_bones_set
        purr_box2d_unity_shards purr_box3d_unity_moved purr_box3d_unity_shards purr_godot_links purr_godot_obstacles
        purr_navigation_agent_bodies purr_navigation_layers purr_unity_added_uses purr_unity_part_prefabs
    NO_POINTER_OVERFLOW
        purr_box2d_shapes purr_godot_package purr_navigation_agent purr_navigation_avoid
        purr_navigation_link purr_navigation_link_break purr_navigation_obstacle)

# Every test here whose program links the platform layer ticks a game on its pool: the label `threads`, which the
# tsan preset runs (cmake/ThreadTests.cmake)
purr_threads_tests_linking_platform(EXCEPT purr_navigation_link purr_navigation_link_break)
