# What purrc says of Purr lowered from a Unity project's C# (csharp_diagnostics/, a project's Library/Purr/csharp/
# as the lowering leaves it: each assembly's Purr, its .purr.map and its identities): at the C# file and line, as a
# C# compiler says it (`Assets/Spawner.cs(5,12): error: ...`), with the C# line under it and not the Purr's, and in
# C#'s words with the fix in C#. Each assembly is compiled alone, from the project's folder, as `purr unity` does.
#
#   cmake -DPURRC=<purrc> -DSOURCE=<csharp_diagnostics folder> -DOUT=<scratch folder> -P csharp_diagnostics.cmake

# Compiles `assembly`'s Purr (with the packages ${packages} names); `fails` whether it must fail; then every text after
# it must be in what purrc said, and no path of the lowered Purr nor a Purr word a C# developer never writes
function(expect assembly fails)
    file(MAKE_DIRECTORY "${OUT}/${assembly}")
    execute_process(COMMAND "${PURRC}" "Library/Purr/csharp/${assembly}.purr" -o "${OUT}/${assembly}" ${packages}
        WORKING_DIRECTORY "${SOURCE}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE said)
    if("${out}${said}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report:\n${out}${said}")
    endif()
    if(fails AND code EQUAL 0)
        message(FATAL_ERROR "${assembly}: purrc should have failed, and said:\n${said}")
    elseif(NOT fails AND NOT code EQUAL 0)
        message(FATAL_ERROR "${assembly}: purrc failed (${code}):\n${said}")
    endif()
    foreach(text IN LISTS ARGN)
        string(FIND "${said}" "${text}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${assembly}: purrc should have said\n  ${text}\nand said:\n${said}")
        endif()
    endforeach()
    set(LAST_SAID "${said}" PARENT_SCOPE)
    # The words purrc writes, not the C# line it shows under them (`    5 |     public Mover playerPrefab;`), which is the developer's
    string(REGEX REPLACE "(^|\n) *[0-9]+ \\|[^\n]*" "" prose "${said}")
    foreach(text IN ITEMS ".purr:" "entity" "system" "Prefab<" "Spawn(" "Body" "Owner,")
        string(FIND "${prose}" "${text}" at)
        if(NOT at EQUAL -1)
            message(FATAL_ERROR "${assembly}: purrc said '${text}', which is the Purr's and not the C#'s:\n${said}")
        endif()
    endforeach()
endfunction()

# A [Simulate] method no object has the class of: named as the C# has it, at its line; a static one too, whose Purr
# name has its class in it as an instance method's has (`Walker_Drift`)
expect(Walker FALSE
    "Assets/Walker.cs(9,5): warning: `Walker.Walk` never runs: no GameObject in a scene or prefab has Walker, and no code adds it"
    "    9 |     void Walk()"
    "Assets/Walker.cs(16,5): warning: `Walker.Drift` never runs: no GameObject in a scene or prefab has Walker, and no code adds it"
    "   16 |     static void Drift(Walker walker) => walker.speed *= 0.5f;"
    "= note: add Walker to a GameObject in a scene or a prefab")

# The same two of a class in a package: a game may use only part of one, so nothing is said of it. The event nothing
# sends is the game's own, and is. Cheetah's own package is one wherever it is (Unity's PlayerSpawner)
expect(Packaged FALSE
    "Assets/Horn.cs(6,5): warning: ")
foreach(quiet IN ITEMS "PackageCache" "dev.purrnet.cheetah" "Drift" "Strolled")
    if(LAST_SAID MATCHES "${quiet}")
        message(FATAL_ERROR "Packaged: purrc should say nothing of a package's code (${quiet}), and said:\n${LAST_SAID}")
    endif()
endforeach()

# A static class's [Simulate] methods, and those of a class in it (`Wind+Gusts` in the facts), of one name
expect(Wind FALSE
    "Assets/Wind.cs(12,5): warning: `Wind.Blow` never runs: no GameObject in a scene or prefab has Leaf, and no code adds it"
    "   12 |     static void Blow(ref Leaf leaf) => leaf.drift += 1;"
    "Assets/Wind.cs(17,9): warning: `Wind.Gusts.Blow` never runs: no GameObject in a scene or prefab has Leaf, and no code adds it")

# Two handlers of one event C# tells apart and the simulation can't, and an order that names one of two
expect(Echo TRUE
    "error: another `Echo.Heard` runs at the same moment with the same components. Rename one of them"
    "error: `Echo.Rung` names 2 methods, so this doesn't say which. Give the one you mean a name of its own")

# A field of a simulated class's type, which is a prefab with it on its root, where the project has none
expect(Spawner TRUE
    "Assets/Spawner.cs(5,12): error: the project has no prefab with Mover on its root GameObject"
    "    5 |     public Mover playerPrefab;"
    "= note: drag a GameObject with Mover into the Project window, then set the field to it in the Inspector")

# ...and one of a component of a package's, by its name in C#
set(packages --package Box3D "${SOURCE}/../../../packages/box3d/box3d.purr")
expect(Thrower TRUE
    "Assets/Thrower.cs(5,12): error: the project has no prefab with PurrRigidbody on its root GameObject"
    "    5 |     public PurrRigidbody ballPrefab;"
    "= note: drag a GameObject with PurrRigidbody into the Project window, then set the field to it in the Inspector")
set(packages)

# A method of a class's base, run for the class: the base comes with it, so only the class is to add. And one that needs
# an owner and a PurrRigidbody2D: an owner is no component (GiveOwnership gives one), and Box2D's Body is the
# PurrRigidbody2D the C# has
set(packages --package Box2D "${SOURCE}/../../../packages/box2d/box2d.purr")
expect(Platform FALSE
    "Assets/Platform.cs(8,5): warning: `FlyerEnemy.Tick` never runs: no GameObject in a scene or prefab has FlyerEnemy, and no code adds it"
    "= note: add FlyerEnemy to a GameObject in a scene or a prefab\n"
    "`PlatformPlayer.Move` never runs: no GameObject in a scene or prefab has PlatformPlayer and PurrRigidbody2D together with an owner, and no code adds them"
    "= note: add PlatformPlayer and PurrRigidbody2D to a GameObject in a scene or a prefab, all on the same GameObject"
    "= note: a GameObject has an owner once simulated code calls GiveOwnership(player) on it")
set(packages)

# A class's component reached through a field of another class no GameObject has with it: no Spawn(...) of the Purr's
expect(Fighter TRUE
    "Assets/Fighter.cs(11,30): error: no GameObject in a scene or prefab has both Fighter and Hurt, so this is never there"
    "= note: put Fighter and Hurt on the same GameObject, in its scene or its prefab")
