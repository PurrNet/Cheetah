# The Godot addon's tests, in a real Godot with no window (--headless), each launch under a time limit (run.cmake).
# They need a Godot, which no machine has unless it was given one: there is a test only where the configure names its
# console executable (on Windows the _console.exe beside the editor, whose output a test reads):
#   cmake --preset release "-DPURR_GODOT=<Godot console executable>" [-DPURR_TEST_INSTALLATION=<folder>]
#   purr_godot_lower: the lowering of GDScript to Purr against its fixtures (lower/), and Godot's 2D physics nodes and
#     cars made in scenes (physics2d_cases.gd, vehicles_cases.gd, spawner_cases.gd, mesh_cases.gd, shapes_cases.gd, carried_cases.gd, pointed_cases.gd, rays_cases.gd, paths_cases.gd, tiles_cases.gd, navigation_cases.gd, plain_scripts_cases.gd, found_cases.gd, settings_cases.gd), with Godot alone; Simulated.worker and Simulated.start_worker where no game
#     runs (workers_plain.gd), what the packages say to a script outside simulated code (plain_calls.gd), and the packets of
#     Session.send_packet as bytes and back (packets_cases.gd)
#   purr_godot_first_open: a project opened in the editor for the first time with no purr on the machine: the addon
#     fetches its purr, with no crash and no script error (first_open.mjs)
#   purr_godot_fetch: the addon's fetch of its own purr against every fault of C10_fetch_faults, a build that waits for it, and
#     a purr the developer names (fetch.mjs)
#   purr_godot_programs: the programs the addon starts, as Godot opens folders on another thread (programs.mjs)
#   purr_godot_packages: the PurrNet Packages window (addons/purrnet) alone in a project, against the purrnet.dev that
#     Unreal's window is held to (tools/packages_site.mjs), with the same installs and removals (packages.mjs)
#   purr_godot_update: the Cheetah panel's Update button, for a newer release, one that isn't, and one whose download
#     fails (update.mjs)
#   purr_godot_first_game: the first game of the addon's docs (docs/getting-started.md), its scripts read out of the page,
#     built in a fresh project, played alone and by two Godots on this machine, and tested by the testing page's
#     scripts (docs/testing.md: the build, a test without a window, two machines) (first_game.mjs)
#   purr_godot_consensus_rooms: Consensus rooms (rooms/): a new project's Hosting Mode, a room of the editor's Play whose
#     build the editor registers, a second game that plays on in it, an export's build registered as it's made, and two
#     editors that change values in it; the relay and purrnet.dev are this machine's (consensus_rooms.mjs)
#   purr_godot_start_flags, purr_godot_csharp_start_flags: two games that host or join by themselves as they start, and the
#     dedicated server Play runs asking the game's own check of who joins (start_flags.mjs)
#   purr_godot_headless: a project set up with no editor (the plugin on in project.godot, no autoload), built by a script,
#     a test that adds the main scene, a run and the editor, each with no error, warning or leak (headless.mjs)
#   purr_godot_menu_scene, purr_godot_csharp_menu_scene: a game that opens in a menu, with the scripts of docs/pages/scenes.md:
#     the menu over the level, a lobby whose command opens the level, and a standalone menu that selects a level
#     after a failed join (menu_scene.mjs)
#   purr_godot_resume, purr_godot_csharp_resume: Play stopped and pressed again in a real editor goes on with its match, or
#     starts over and says why (resume.mjs)
#   purr_godot_inspect, purr_godot_csharp_inspect: values of a played game's nodes changed in a real editor's Inspector: each
#     kind goes into the match, one it can't have is refused, and another machine's match is read only, with why (inspect.mjs)
#   purr_godot_port: "Make Simulated" over a game written the ordinary way: what it changes, what it lists as left, and the
#     same keys ending the same way before and after (port.mjs)
#   purr_godot_docs_shooter: the shooter of docs/pages/shooter.md, imported, built, tested and played by the commands of
#     docs/pages/testing.md three times over, each process ending with 0 (docs_shooter.mjs)
#   purr_godot_shove: a whole game written from the addon's pages (shove/), made in an empty project from the install on
#     and played by its own buttons and keys; the plugin not ticked is said (shove.mjs; --online by hand)
#   purr_docs_godot: the developer pages' GDScript examples (docs/ and the addon's own docs/), each project lowered with no
#     problem and the Purr it becomes checked by purrc as a build checks it
#   purr_godot_demo: the demo (godot/Demo) built with an installed purr and played: a player spawned, targets
#     swaying, a bullet fired, Restart sent, two workers awaited and three started by their handles (probe/carver.gd)
#   purr_godot_demo2d: the 2D playground (godot/Demo2D) built and played alone (play2d.gd: a character on a
#     TileMapLayer, a pendulum, a spring, an Area2D), by two machines (net_host.gd), and hot reloaded (hot_reload2d.gd)
#   purr_godot_auth, purr_godot_csharp_auth: who joins checked by the game's own class (auth/), in GDScript and C#: two
#     machines, and a dedicated server with the check in a program beside it
#   purr_godot_csharp_linked: a C# game (linked/): nodes dragged into its scripts' fields are the match's, nodes under
#     the root of a scene code makes are made with it, a SimulatedComponent child's fields are on its parent's entity
#     (in the main scene and in a scene code makes), and a push beside a body's middle turns it
#   purr_godot_csharp_crowd: one node and 10,000 moving position/velocity rows, timed apart from the mixed scene
#   purr_godot_members, purr_godot_csharp_members: a crowd of 10,000 (members/) shown standing, walking, coming and
#     going, with a view on each, and a thousand sending an event a tick, in both languages: the runner's frame printed
#     beside a hand-written loop's, and every node shown where the match has it
#   purr_godot_data: a script's data classes (data/) read off its node by this machine's code: real objects, in a list, a
#     dictionary and a variable, written by the extension and by the runner's GDScript
#   purr_godot_placed: the components of .purr files on nodes of a scene (placed/), with no script and with simulated GDScript
#     that holds them, extends one and hands them to their functions: each has the match's values, and what names one has
#     its node, written by the extension and by the runner's GDScript
#   purr_godot_csharp_placed: the same scene with C# scripts, whose nodes purr writes in C#
#   purr_godot_heard, purr_godot_csharp_heard: an event of each kind of field heard by its node, as predicted and as
#     confirmed, on nodes that come and go and by handlers that ask for another event as they run (heard/), played twice:
#     raised by the extension and C#, and raised by the runner's GDScript. Both hear the same in the same order
#   purr_godot_csharp_readers: a game with a field of each kind, and a car (readers/), whose every packet the extension
#     and the web's reader both read, and find the same in (both_readers.gd, which the heard, vehicles and animator
#     tests run too); its commands and workers too
#   purr_godot_edit, purr_godot_csharp_edit: a line of the demo's player changed until its game is built, by parts,
#     printed (bench_edit.gd)
#   purr_godot_linked2d, purr_godot_csharp_linked2d: the same of nodes under 2D bodies (linked2d/), in both languages
#   purr_godot_physics: a rig of Godot's physics nodes (physics/) as the main scene: a scaled crate, a body of two
#     spheres a ray finds, bobs on a PinJoint3D and a HingeJoint3D
#   purr_godot_aim: simulated code's camera rays (aim/): two machines with no window, each pointing at a pixel of its
#     own, each player's Aimer holding its owner's camera ray on both. Then a player whose ticks take most of their time
#     (slow/): its taps are at the host before the frame they're of is over, and in the match
#   purr_godot_scenes: simulated code's scene changes (scenes/): two machines with no window, the level again and then
#     the next level, each player's body made again in each fresh copy, the client's hashes the host's.
#     Then one machine: a level's old nodes are gone before the next one's wake, and a saved match takes a menu's place
#   purr_godot_physics2d: a rig of Godot's 2D physics nodes (physics2d/) in the match, held to the same scene on
#     Godot's own 2D physics (twin2d.gd): rest on a floor and a TileMapLayer, a pin's swing, a character's run
#   purr_godot_shapes, purr_godot_shapes2d, purr_godot_csharp_shapes, purr_godot_csharp_shapes2d: collision shapes simulated code turns off and on (shapes/): what stood on one
#     falls, a character moves by the one that's on, and each node shows `disabled` as the match has it
#   purr_godot_carried, purr_godot_carried2d, purr_godot_csharp_carried, purr_godot_csharp_carried2d: static bodies,
#     platforms and areas under nodes that move, turn and grow (carried/) go with them, collided with and shown, in the
#     main scene and in one code makes, and a body with no script that code moves by a field is shown where it is
#   purr_godot_made, purr_godot_made2d, purr_godot_csharp_made, purr_godot_csharp_made2d: bodies that code makes and asks
#     things of in the same tick (made/): a velocity, a push, layers, by any name each has
#   purr_godot_numbers, purr_godot_csharp_numbers: a match saved in one build shows the same scenes and is in the same level in
#     later ones, which have more scenes before those (numbers/), and one whose scene is gone is named and not shown
#   purr_godot_found, purr_godot_csharp_found: scenes that code loads by paths worked out as the game runs, which nothing else names (found/)
#   purr_godot_resources, purr_godot_csharp_resources: the project's Resources that code reads, keeps, finds by their paths and is sent (resources/)
#   purr_godot_pointed, purr_godot_pointed2d, purr_godot_csharp_pointed, purr_godot_csharp_pointed2d: plain nodes that
#     simulated fields are set to (pointed/) are in the match for their places, go with what they're under and are shown there
#   purr_godot_under, purr_godot_under2d, purr_godot_csharp_under, purr_godot_csharp_under2d: nodes under plain ones that
#     are moved, turned and scaled in the scene (under/) have the place on them that Godot gives, read and set, by their
#     own code and by another's, and as they go under a simulated node or are made there
#   purr_godot_csharp_objects: objects of the game's own classes that the match keeps (objects/), alone, of a family and in each
#     collection, as a HUD in plain C# reads them in each frame
#   purr_godot_rays, purr_godot_rays2d, purr_godot_csharp_rays, purr_godot_csharp_rays2d: RayCast nodes simulated code asks
#     (rays/) meet what Godot's would, by themselves and by force_raycast_update, and stay on a body that falls fast
#   purr_godot_angles, purr_godot_angles2d, purr_godot_csharp_angles, purr_godot_csharp_angles2d: nodes simulated code turns
#     by their angles (angles/) read what Godot's own nodes do that are turned the same way
#   purr_godot_tiles2d, purr_godot_csharp_tiles2d: TileMapLayers simulated code changes (tiles/), of each shape of cell and on a
#     body that moves, shown and solid where Godot's own are after each round, dug from under a crate and tunnelled through
#   purr_godot_paths, purr_godot_csharp_paths: nodes that code finds by their paths, from its own and from the scene's root (paths/)
#   purr_godot_navigation, purr_godot_csharp_navigation: paths, rays and nearest ground over a scene's NavigationRegion3Ds
#     (navigation/), held to what Godot's own server says of them, on an island code makes and a ferry that moves too
#   purr_godot_animator, purr_godot_csharp_animator: a PurrAnimator in the match (animator/): the pose it draws, each packet
#     read by the extension and by the web's GDScript, and what this machine's own script or plain C# asks of one: reads
#     answered from what is shown, changes refused (ask.gd, ask_csharp.gd)
#   purr_godot_animator2d, purr_godot_csharp_animator2d: a 2D rig of Bone2D and other Node2D nodes (animator2d/), with bodies
#     and simulated nodes on its bones: where the pose has them in the match and on the screen, and what the bake refuses
#   purr_godot_looks, purr_godot_csharp_looks: what a PurrAnimator's animations change that the match doesn't have (looks/:
#     sprites, colours, lights, blend shapes, a script's own), beside twins that Godot's own AnimationTree plays
#   purr_godot_strikes, purr_godot_strikes2d, purr_godot_csharp_strikes, purr_godot_csharp_strikes2d: what a PurrAnimator's
#     animations set of the match (strikes/: a shape, an area, fields of a node, of its component and of a node under it), in the
#     main scene and in one code makes, tick by tick as the animations have it
#   purr_godot_spaces: blend spaces in each Sync Mode and Blend Mode (spaces/), beside such twins
#   purr_godot_attributes: what each `#@...` above a function runs (attributes/), on two machines (attributes_host.gd)
#   purr_godot_vehicles, purr_godot_csharp_vehicles: a VehicleBody3D and its VehicleWheel3D nodes (vehicles/) in the
#     match, held to the same scene on Godot's own (twin_vehicles.gd): off, a turn and the brakes; a car code makes, and a
#     plain one, in both languages
#   purr_godot_pedals, purr_godot_csharp_pedals: a PurrCar (pedals/) driven by its car's code and by another node's, as
#     fast as its Inspector says, in both languages
#   purr_godot_spawner, purr_godot_csharp_spawner: the player spawners (spawner/) on two machines, one of which leaves and
#     comes back, in both languages
#   purr_godot_bench_tick: what the demo's (3D) frame costs in the runner, printed (bench_tick.gd), never failed on
#   purr_godot_exports: the demo exported by Godot for this system and for Linux, and both players run and compared
#     (export_players.mjs), where the configure names Godot's export templates (-DPURR_GODOT_TEMPLATES=<folder>)
#   purr_godot_web_export: getting started's game exported by Godot for the web and played in a headless browser, its time
#     travel driven from GDScript (export_web.mjs), where the configure names the templates
#   purr_godot_marks: what the script editor offers and colours of `#@simulate`, and Update Scripts
#   purr_godot_panel: the editor with no window: a script with a problem saved, its row in the Cheetah panel
#     double-clicked, the script opened at the line
set(PURR_GODOT "" CACHE FILEPATH "A Godot 4.5 or later, by its console executable, that the Godot addon's tests run in")
set(PURR_GODOT_DOTNET "" CACHE FILEPATH "A Godot 4.5+ .NET (Mono) console executable for live Godot C# addon tests (auto-detected when PURR_GODOT has GodotSharp beside it)")
set(PURR_GODOT_TEMPLATES "" CACHE PATH "The export templates of PURR_GODOT's version, unpacked, that the exported players' test exports with")
if(PURR_GODOT AND NOT PURR_GODOT_DOTNET)
    get_filename_component(_purr_godot_dir "${PURR_GODOT}" DIRECTORY)
    if(EXISTS "${_purr_godot_dir}/GodotSharp")
        set(PURR_GODOT_DOTNET "${PURR_GODOT}")
    endif()
endif()
if(NOT PURR_GODOT AND NOT PURR_GODOT_DOTNET)
    return()
endif()
if(PURR_GODOT AND (NOT EXISTS "${PURR_GODOT}" OR IS_DIRECTORY "${PURR_GODOT}"))
    message(FATAL_ERROR "PURR_GODOT names ${PURR_GODOT}, which is no file: name Godot's console executable "
                        "(Godot_v4.x-stable_win64_console.exe on Windows, the Godot binary elsewhere)")
endif()
if(PURR_GODOT_DOTNET AND (NOT EXISTS "${PURR_GODOT_DOTNET}" OR IS_DIRECTORY "${PURR_GODOT_DOTNET}"))
    message(FATAL_ERROR "PURR_GODOT_DOTNET names ${PURR_GODOT_DOTNET}, which is no file: name Godot .NET's console executable "
                        "(Godot_v4.x-stable_mono_win64_console.exe on Windows, the Godot .NET binary elsewhere)")
endif()

if(PURR_GODOT)

# The lowering fixtures check shared declarations with the compiler built here.
add_dependencies(purr_godot_addon purr_cli)
set(purr_godot_run
    "${CMAKE_COMMAND}" "-DGODOT=${PURR_GODOT}" "-DADDON=${CMAKE_BINARY_DIR}/godot/addons/purr"
    "-DDEMO=${PROJECT_SOURCE_DIR}/godot/Demo" "-DTESTS=${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME purr_godot_lower
    COMMAND ${purr_godot_run} -DMODE=lower "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/lower"
        "-DBINDINGS_CLI=$<TARGET_FILE:purr_cli>" "-DPURRC=$<TARGET_FILE:purrc>" "-DPACKAGES=${PROJECT_SOURCE_DIR}/packages"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
set_tests_properties(purr_godot_lower PROPERTIES TIMEOUT 900 LABELS godot)
foreach(part 1 2 3)
    add_test(NAME purr_godot_effects_${part}
        COMMAND ${purr_godot_run} -DMODE=effects -DPART=${part}/3 "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/effects_${part}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_effects_${part} PROPERTIES TIMEOUT 900 LABELS godot)
endforeach()
if(PURR_NODE)
    add_test(NAME purr_godot_first_open
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/first_open.mjs" --godot "${PURR_GODOT}"
            --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --work "${CMAKE_CURRENT_BINARY_DIR}/first_open")
    set_tests_properties(purr_godot_first_open PROPERTIES TIMEOUT 300 LABELS godot)
    # The addon's fetch of its own purr, held to the server every engine's is (C10_fetch_faults)
    add_test(NAME purr_godot_fetch
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/fetch.mjs" --godot "${PURR_GODOT}"
            --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "$<TARGET_FILE:purr_cli>" --work "${CMAKE_CURRENT_BINARY_DIR}/fetch")
    set_tests_properties(purr_godot_fetch PROPERTIES TIMEOUT 900 LABELS godot)
    add_test(NAME purr_godot_programs
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/programs.mjs" --godot "${PURR_GODOT}"
            --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --work "${CMAKE_CURRENT_BINARY_DIR}/programs")
    set_tests_properties(purr_godot_programs PROPERTIES TIMEOUT 180 LABELS godot)
    # The PurrNet Packages window, in a project that has it alone, against the purrnet.dev that Unreal's is held to
    add_test(NAME purr_godot_packages
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/packages.mjs" --godot "${PURR_GODOT}"
            --work "${CMAKE_CURRENT_BINARY_DIR}/packages")
    set_tests_properties(purr_godot_packages PROPERTIES TIMEOUT 900 LABELS godot)
    # The Cheetah panel's Update button, against a GitHub of this machine's own
    add_test(NAME purr_godot_update
        COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/update.mjs" --godot "${PURR_GODOT}"
            --work "${CMAKE_CURRENT_BINARY_DIR}/update")
    set_tests_properties(purr_godot_update PROPERTIES TIMEOUT 900 LABELS godot)
endif()
# The developer pages' GDScript examples (docs/README.md), lowered as the examples of C# and TypeScript are
if(PURR_NODE)
    add_test(NAME purr_docs_godot
        COMMAND ${purr_godot_run} -DMODE=docs "-DNODE=${PURR_NODE}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/docs"
            "-DPURRC=$<TARGET_FILE:purrc>" "-DPACKAGES=${PROJECT_SOURCE_DIR}/packages" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    # Nine pages have a project of their own, imported and lowered: 20 launches of Godot, each with its own limit
    set_tests_properties(purr_docs_godot PROPERTIES TIMEOUT 900 LABELS "godot;docs")
endif()
if(PURR_TEST_INSTALLATION)
    if(PURR_NODE)
        # One game in every engine's language, lowered and run, here as GDScript's needs
        # Godot; they skip until web/'s packages are built
        set(purr_installed "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}")
        set(conformance "${PROJECT_SOURCE_DIR}/tests/conformance")
        add_test(NAME purr_conformance_c05 COMMAND "${PURR_NODE}" "${conformance}/c05/run_c05.mjs" --dotnet --compare
            --purr "${purr_installed}" --purrc "$<TARGET_FILE:purrc>" --godot "${PURR_GODOT}")
        add_test(NAME purr_conformance_courier COMMAND "${PURR_NODE}" "${conformance}/courier/run.mjs" "${purr_installed}" "${PURR_GODOT}")
        add_test(NAME purr_conformance_shared COMMAND "${PURR_NODE}" "${conformance}/shared/run.mjs" "${purr_installed}"
            "$<TARGET_FILE:purrc>" "${PURR_GODOT}")
        set_tests_properties(purr_conformance_c05 purr_conformance_courier purr_conformance_shared PROPERTIES
            TIMEOUT 1200 LABELS conformance SKIP_REGULAR_EXPRESSION "not built .run npm install")
        add_test(NAME purr_godot_first_game
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/first_game.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/first_game")
        set_tests_properties(purr_godot_first_game PROPERTIES TIMEOUT 600 LABELS godot)
        # Consensus rooms: the setting, the editor's registration and an export's, against a relay of this machine's
        add_test(NAME purr_godot_consensus_rooms
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/consensus_rooms.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/consensus_rooms")
        set_tests_properties(purr_godot_consensus_rooms PROPERTIES TIMEOUT 1800 LABELS godot)
        # Play, Stop and Play again: a new test room, without the stopped Play's players
        add_test(NAME purr_godot_play_again
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/play_again.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/play_again")
        set_tests_properties(purr_godot_play_again PROPERTIES TIMEOUT 600 LABELS godot)
        add_test(NAME purr_godot_start_flags
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/start_flags.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/start_flags")
        set_tests_properties(purr_godot_start_flags PROPERTIES TIMEOUT 600 LABELS godot)
    endif()
    if(PURR_NODE)
        add_test(NAME purr_godot_headless
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/headless.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/headless")
        set_tests_properties(purr_godot_headless PROPERTIES TIMEOUT 900 LABELS godot)
        add_test(NAME purr_godot_menu_scene
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/menu_scene.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/menu_scene")
        set_tests_properties(purr_godot_menu_scene PROPERTIES TIMEOUT 600 LABELS godot)
        add_test(NAME purr_godot_resume
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/resume.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/resume")
        set_tests_properties(purr_godot_resume PROPERTIES TIMEOUT 900 LABELS godot)
        # Values changed in the editor's Inspector while it plays
        add_test(NAME purr_godot_inspect
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/inspect.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/inspect")
        set_tests_properties(purr_godot_inspect PROPERTIES TIMEOUT 900 LABELS godot)
        add_test(NAME purr_godot_port
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/port.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/port")
        set_tests_properties(purr_godot_port PROPERTIES TIMEOUT 600 LABELS godot)
        add_test(NAME purr_godot_docs_shooter
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/docs_shooter.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/docs_shooter")
        set_tests_properties(purr_godot_docs_shooter PROPERTIES TIMEOUT 900 LABELS godot)
    endif()
    if(PURR_NODE)
        add_test(NAME purr_godot_shove
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/shove.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/shove")
        set_tests_properties(purr_godot_shove PROPERTIES TIMEOUT 900 LABELS godot)
    endif()
    add_test(NAME purr_godot_demo
        COMMAND ${purr_godot_run} -DMODE=demo "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/demo" "-DNODE=${PURR_NODE}" "-DRELAY=${PROJECT_SOURCE_DIR}/relay/relay.mjs"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_demo PROPERTIES TIMEOUT 2400 LABELS godot)
    if(PURR_GODOT_TEMPLATES AND PURR_NODE)
        add_test(NAME purr_godot_exports
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/export_players.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --templates "${PURR_GODOT_TEMPLATES}" --work "${CMAKE_CURRENT_BINARY_DIR}/exports")
        set_tests_properties(purr_godot_exports PROPERTIES TIMEOUT 1200 LABELS godot)
        add_test(NAME purr_godot_web_export
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/export_web.mjs" --godot "${PURR_GODOT}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --templates "${PURR_GODOT_TEMPLATES}" --work "${CMAKE_CURRENT_BINARY_DIR}/web_export")
        set_tests_properties(purr_godot_web_export PROPERTIES TIMEOUT 600 LABELS godot)
    endif()
    add_test(NAME purr_godot_demo2d
        COMMAND "${CMAKE_COMMAND}" "-DGODOT=${PURR_GODOT}" "-DADDON=${CMAKE_BINARY_DIR}/godot/addons/purr"
            "-DDEMO=${PROJECT_SOURCE_DIR}/godot/Demo2D" "-DTESTS=${CMAKE_CURRENT_SOURCE_DIR}" -DMODE=demo2d
            "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/demo2d" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_demo2d PROPERTIES TIMEOUT 600 LABELS godot)
    add_test(NAME purr_godot_auth
        COMMAND "${CMAKE_COMMAND}" "-DGODOT=${PURR_GODOT}" "-DADDON=${CMAKE_BINARY_DIR}/godot/addons/purr"
            "-DDEMO=${PROJECT_SOURCE_DIR}/godot/Demo2D" "-DTESTS=${CMAKE_CURRENT_SOURCE_DIR}" -DMODE=auth
            "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/auth" "-DNODE=${PURR_NODE}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_auth PROPERTIES TIMEOUT 1200 LABELS godot RESOURCE_LOCK purr_godot_auth_port)
    add_test(NAME purr_godot_physics
        COMMAND ${purr_godot_run} -DMODE=physics "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/physics" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_physics PROPERTIES TIMEOUT 400 LABELS godot)
    add_test(NAME purr_godot_aim
        COMMAND ${purr_godot_run} -DMODE=aim "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aim" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_aim PROPERTIES TIMEOUT 600 LABELS godot)
    add_test(NAME purr_godot_attributes
        COMMAND ${purr_godot_run} -DMODE=attributes "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/attributes" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_attributes PROPERTIES TIMEOUT 600 LABELS godot)
    add_test(NAME purr_godot_scenes
        COMMAND ${purr_godot_run} -DMODE=scenes "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/scenes" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_scenes PROPERTIES TIMEOUT 500 LABELS godot)
    add_test(NAME purr_godot_animator
        COMMAND ${purr_godot_run} -DMODE=animator "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/animator" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_animator PROPERTIES TIMEOUT 400 LABELS godot)
    add_test(NAME purr_godot_animator2d
        COMMAND ${purr_godot_run} -DMODE=animator2d "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/animator2d" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_animator2d PROPERTIES TIMEOUT 400 LABELS godot)
    add_test(NAME purr_godot_looks
        COMMAND ${purr_godot_run} -DMODE=looks "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/looks" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_looks PROPERTIES TIMEOUT 400 LABELS godot)
    add_test(NAME purr_godot_spaces
        COMMAND ${purr_godot_run} -DMODE=spaces "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/spaces" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_spaces PROPERTIES TIMEOUT 400 LABELS godot)
    add_test(NAME purr_godot_physics2d
        COMMAND ${purr_godot_run} -DMODE=physics2d "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/physics2d" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_physics2d PROPERTIES TIMEOUT 600 LABELS godot)
    foreach(rig shapes shapes2d carried carried2d pointed pointed2d under under2d made made2d rays rays2d disabled disabled2d navigation agents angles angles2d numbers tiles2d found paths resources strikes strikes2d)
        add_test(NAME purr_godot_${rig}
            COMMAND ${purr_godot_run} -DMODE=${rig} "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/${rig}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
        set_tests_properties(purr_godot_${rig} PROPERTIES TIMEOUT 500 LABELS godot)
    endforeach()
    add_test(NAME purr_godot_vehicles
        COMMAND ${purr_godot_run} -DMODE=vehicles "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vehicles" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_vehicles PROPERTIES TIMEOUT 600 LABELS godot)
    add_test(NAME purr_godot_pedals
        COMMAND ${purr_godot_run} -DMODE=pedals "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pedals" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_pedals PROPERTIES TIMEOUT 600 LABELS godot)
    add_test(NAME purr_godot_spawner
        COMMAND ${purr_godot_run} -DMODE=spawner "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/spawner" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_spawner PROPERTIES TIMEOUT 600 LABELS godot)
    add_test(NAME purr_godot_linked2d
        COMMAND ${purr_godot_run} -DMODE=linked2d "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/linked2d" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_linked2d PROPERTIES TIMEOUT 400 LABELS godot)
    add_test(NAME purr_godot_bench_tick
        COMMAND ${purr_godot_run} -DMODE=bench "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/bench" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_bench_tick PROPERTIES TIMEOUT 600 LABELS "godot;bench")
    add_test(NAME purr_godot_members
        COMMAND ${purr_godot_run} -DMODE=members "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/members" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_members PROPERTIES TIMEOUT 900 LABELS "godot;bench")
    add_test(NAME purr_godot_repair
        COMMAND ${purr_godot_run} -DMODE=repair "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/repair" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_repair PROPERTIES TIMEOUT 600 LABELS "godot")
    add_test(NAME purr_godot_data
        COMMAND ${purr_godot_run} -DMODE=data "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/data" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_data PROPERTIES TIMEOUT 600 LABELS "godot")
    add_test(NAME purr_godot_placed
        COMMAND ${purr_godot_run} -DMODE=placed "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/placed" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_placed PROPERTIES TIMEOUT 600 LABELS "godot")
    add_test(NAME purr_godot_heard
        COMMAND ${purr_godot_run} -DMODE=heard "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/heard" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_heard PROPERTIES TIMEOUT 600 LABELS "godot")
    add_test(NAME purr_godot_edit
        COMMAND ${purr_godot_run} -DMODE=edit "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/edit" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_edit PROPERTIES TIMEOUT 900 LABELS "godot;bench")
    add_test(NAME purr_godot_marks
        COMMAND ${purr_godot_run} -DMODE=marks "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/marks" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_marks PROPERTIES TIMEOUT 300 LABELS godot)
    add_test(NAME purr_godot_panel
        COMMAND ${purr_godot_run} -DMODE=panel "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/panel" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_panel PROPERTIES TIMEOUT 300 LABELS godot)
endif()
endif()

if(PURR_GODOT_DOTNET AND PURR_TEST_INSTALLATION)
    # The C# suites build with the purr-cs the installation has beside purr, found as the addon finds it for a user
    # (no PURR_CS, no build of this tree's): an installation made as a release's archive is (cmake/package.cmake)
    # has it, and run.cmake fails one without it
    set(purr_godot_csharp_run
        "${CMAKE_COMMAND}" "-DGODOT=${PURR_GODOT_DOTNET}" "-DADDON=${CMAKE_BINARY_DIR}/godot/addons/purr"
        "-DDEMO=${PROJECT_SOURCE_DIR}/godot/DemoCSharp" "-DTESTS=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DPURR=${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
        "-DPURR_CS_BESIDE=${PURR_TEST_INSTALLATION}/bin/purr-cs.dll" "-DDOTNET=${PURR_DOTNET}")
    add_test(NAME purr_godot_csharp_live
        COMMAND ${purr_godot_csharp_run} -DMODE=demo_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/demo_csharp" "-DNODE=${PURR_NODE}" "-DRELAY=${PROJECT_SOURCE_DIR}/relay/relay.mjs"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_live PROPERTIES TIMEOUT 2400 LABELS "godot;godot-csharp")
    if(PURR_NODE)
        add_test(NAME purr_godot_csharp_menu_scene
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/menu_scene.mjs" --csharp --godot "${PURR_GODOT_DOTNET}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/menu_scene_csharp")
        set_tests_properties(purr_godot_csharp_menu_scene PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
        add_test(NAME purr_godot_csharp_resume
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/resume.mjs" --csharp --godot "${PURR_GODOT_DOTNET}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/resume_csharp")
        set_tests_properties(purr_godot_csharp_resume PROPERTIES TIMEOUT 900 LABELS "godot;godot-csharp")
        add_test(NAME purr_godot_csharp_inspect
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/inspect.mjs" --csharp --godot "${PURR_GODOT_DOTNET}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/inspect_csharp")
        set_tests_properties(purr_godot_csharp_inspect PROPERTIES TIMEOUT 900 LABELS "godot;godot-csharp")
        add_test(NAME purr_godot_csharp_start_flags
            COMMAND "${PURR_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/start_flags.mjs" --csharp --godot "${PURR_GODOT_DOTNET}"
                --addon "${CMAKE_BINARY_DIR}/godot/addons/purr" --purr "${PURR_TEST_INSTALLATION}/bin/purr${CMAKE_EXECUTABLE_SUFFIX}"
                --work "${CMAKE_CURRENT_BINARY_DIR}/start_flags_csharp")
        set_tests_properties(purr_godot_csharp_start_flags PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    endif()
    add_test(NAME purr_godot_csharp_animator
        COMMAND ${purr_godot_csharp_run} -DMODE=animator_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/animator_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_animator PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_animator2d
        COMMAND ${purr_godot_csharp_run} -DMODE=animator2d_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/animator2d_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_animator2d PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_looks
        COMMAND ${purr_godot_csharp_run} -DMODE=looks_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/looks_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_looks PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_linked
        COMMAND ${purr_godot_csharp_run} -DMODE=linked_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/linked_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_linked PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_crowd
        COMMAND ${purr_godot_csharp_run} -DMODE=crowd_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/crowd_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_crowd PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp;bench")
    add_test(NAME purr_godot_csharp_members
        COMMAND ${purr_godot_csharp_run} -DMODE=members_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/members_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_members PROPERTIES TIMEOUT 900 LABELS "godot;godot-csharp;bench")
    add_test(NAME purr_godot_csharp_repair
        COMMAND ${purr_godot_csharp_run} -DMODE=repair_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/repair_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_repair PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_heard
        COMMAND ${purr_godot_csharp_run} -DMODE=heard_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/heard_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_heard PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_readers
        COMMAND ${purr_godot_csharp_run} -DMODE=readers_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/readers_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_readers PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_edit
        COMMAND ${purr_godot_csharp_run} -DMODE=edit_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/edit_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_edit PROPERTIES TIMEOUT 900 LABELS "godot;godot-csharp;bench")
    add_test(NAME purr_godot_csharp_linked2d
        COMMAND ${purr_godot_csharp_run} -DMODE=linked2d_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/linked2d_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_linked2d PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp")

    add_test(NAME purr_godot_csharp_placed
        COMMAND ${purr_godot_csharp_run} -DMODE=placed_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/placed_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_placed PROPERTIES TIMEOUT 450 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_vehicles
        COMMAND ${purr_godot_csharp_run} -DMODE=vehicles_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vehicles_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_vehicles PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_pedals
        COMMAND ${purr_godot_csharp_run} -DMODE=pedals_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pedals_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_pedals PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    add_test(NAME purr_godot_csharp_spawner
        COMMAND ${purr_godot_csharp_run} -DMODE=spawner_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/spawner_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_spawner PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    foreach(rig shapes shapes2d carried carried2d pointed pointed2d under under2d made made2d rays rays2d disabled disabled2d navigation agents angles angles2d numbers objects tiles2d found paths resources strikes strikes2d)
        add_test(NAME purr_godot_csharp_${rig}
            COMMAND ${purr_godot_csharp_run} -DMODE=${rig}_csharp
                "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/${rig}_csharp" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
        set_tests_properties(purr_godot_csharp_${rig} PROPERTIES TIMEOUT 600 LABELS "godot;godot-csharp")
    endforeach()
    add_test(NAME purr_godot_csharp_auth
        COMMAND ${purr_godot_csharp_run} -DMODE=auth_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/auth_csharp" "-DNODE=${PURR_NODE}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_auth PROPERTIES TIMEOUT 1500 LABELS "godot;godot-csharp" RESOURCE_LOCK purr_godot_auth_port)
    add_test(NAME purr_godot_csharp_panel
        COMMAND ${purr_godot_csharp_run} -DMODE=panel_csharp
            "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/panel_csharp"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
    set_tests_properties(purr_godot_csharp_panel PROPERTIES TIMEOUT 300 LABELS "godot;godot-csharp")
endif()
