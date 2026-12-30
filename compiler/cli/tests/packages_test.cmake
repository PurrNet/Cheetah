# purr with packages, without the network: packages in folders, and packages
# from git through PURR_GIT_MIRROR, a folder that stands in for every git host
# (compiler/cli/fetch.c), with each repository's list of branches and tags and
# an archive of each commit. `purr schedule` runs the compiler's front end on
# a game, packages and all, which needs no C compiler.
#
# cmake -DPURR=<the purr program> -DWORK=<a scratch folder> -P packages_test.cmake

cmake_minimum_required(VERSION 3.25)
foreach(var PURR WORK)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "Pass -D${var}=...")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
set(mirror "${WORK}/mirror")
set(ENV{PURR_PACKAGES} "${WORK}/cache")
set(ENV{PURR_INTERACTIVE} "")
set(ENV{PURR_GIT_MIRROR} "${mirror}")

# Runs purr in `dir`, and checks how it ended, that what it said has each of
# the texts after EXPECT, and none of those after WITHOUT.
function(purr dir)
    cmake_parse_arguments(ARG "FAILS" "" "ARGS;EXPECT;WITHOUT" ${ARGN})
    execute_process(COMMAND "${PURR}" ${ARG_ARGS} WORKING_DIRECTORY "${dir}"
        RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(said "${out}${err}")
    if("${said}" MATCHES "AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:")
        message(FATAL_ERROR "a sanitizer's report:\n${said}")
    endif()
    if(ARG_FAILS AND code EQUAL 0)
        message(FATAL_ERROR "purr ${ARG_ARGS} should have failed, and said:\n${said}")
    elseif(NOT ARG_FAILS AND NOT code EQUAL 0)
        message(FATAL_ERROR "purr ${ARG_ARGS} failed (${code}):\n${said}")
    endif()
    foreach(text IN LISTS ARG_EXPECT)
        string(FIND "${said}" "${text}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "purr ${ARG_ARGS} should have said '${text}', and said:\n${said}")
        endif()
    endforeach()
    foreach(text IN LISTS ARG_WITHOUT)
        string(FIND "${said}" "${text}" at)
        if(NOT at EQUAL -1)
            message(FATAL_ERROR "purr ${ARG_ARGS} shouldn't have said '${text}', and said:\n${said}")
        endif()
    endforeach()
endfunction()

# That the file is `want` and nothing else.
function(expect_exact path want)
    file(READ "${path}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    if(NOT text STREQUAL want)
        message(FATAL_ERROR "${path} should be:\n${want}\nand is:\n${text}")
    endif()
endfunction()

function(expect_file path)
    file(READ "${path}" text)
    string(REPLACE "\r\n" "\n" text "${text}") # file(WRITE) writes "\r\n" on Windows
    foreach(want IN LISTS ARGN)
        string(FIND "${text}" "${want}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${path} should have '${want}', and has:\n${text}")
        endif()
    endforeach()
endfunction()

# ---------------------------------------------------------------------------
# Symbols on the command line: every accepted repeat reaches the compiler,
# including more than 63 of them. DEBUG still follows mode.

file(WRITE "${WORK}/defines/main.purr" "
#if FLAG0 && FLAG34 && FLAG69
scene Main { }
#else
singleton MissingFlag { int value = missing_late_symbol; }
#endif
#if EXPECT_DEBUG && !DEBUG || EXPECT_RELEASE && DEBUG
singleton WrongMode { int value = wrong_debug_symbol; }
#endif
")
set(define_args)
foreach(i RANGE 0 69)
    list(APPEND define_args --define "FLAG${i}")
endforeach()
purr("${WORK}/defines" ARGS schedule . ${define_args} --define EXPECT_DEBUG EXPECT "defines: 0 systems")
purr("${WORK}/defines" ARGS schedule . --release ${define_args} --define EXPECT_RELEASE EXPECT "defines: 0 systems")

# ---------------------------------------------------------------------------
# Packages in folders

set(games "${WORK}/games")
file(WRITE "${games}/maths/purr.packages" "package Maths\n")
file(WRITE "${games}/maths/step.purr" "namespace Maths;\n\nfloat Step()\n{\n    return 0.5;\n}\n")
file(WRITE "${games}/physics/purr.packages" "package Physics\n../maths\n")
file(WRITE "${games}/physics/body.purr" "namespace Physics;

component Body
{
    float3 position;
    float3 velocity;
}

system Integrate(mut Body body)
{
    body.position += body.velocity * Maths.Step();
}
")
# A game in the package's folder, to try it: not one of the package's files.
file(WRITE "${games}/physics/example/purr.packages" "..\n")
file(WRITE "${games}/physics/example/main.purr" "using Physics;\n\nscene Main { }\n\nevent(EarlySpawned) Setup(with Main)\n{\n    Spawn(Body { });\n}\n")
file(WRITE "${games}/game/main.purr" "using Physics;

scene Main { }

event(EarlySpawned) Setup(with Main)
{
    Spawn(Body { velocity = float3(0, 1, 0) });
}

system Fall(mut Body body)
{
    body.velocity.y -= 1;
}
")

# purr add puts the package in, and nothing of what it needs: that's the package's own line's.
purr("${games}/game" ARGS add ../physics EXPECT "added Physics, from ../physics" WITHOUT "maths" "Maths")
expect_exact("${games}/game/purr.packages" "../physics\n")
purr("${games}/game" ARGS add ../physics EXPECT "Physics is already in purr.packages")
# Packages' files come first, each after those it needs.
purr("${games}/game" ARGS schedule . EXPECT "stage 1  Physics.Integrate" "stage 2  Fall")
purr("${games}/physics/example" ARGS schedule . EXPECT "example: 1 system")
purr("${games}/physics" ARGS schedule . FAILS EXPECT "is package Physics, not a game")
# A folder whose path has a space is written in quotes, and read so.
file(COPY "${games}/physics/" DESTINATION "${games}/my physics")
file(COPY "${games}/maths/" DESTINATION "${games}/my maths")
file(WRITE "${games}/my physics/purr.packages" "package Physics\n\"../my maths\"\n")
file(WRITE "${games}/spaced/main.purr" "scene Main { }\n")
purr("${games}/spaced" ARGS add "../my physics" EXPECT "added Physics, from ../my physics")
expect_exact("${games}/spaced/purr.packages" "\"../my physics\"\n")
purr("${games}/spaced" ARGS schedule . EXPECT "Physics.Integrate")

# Accepted package paths are preserved in full, beyond 1024 bytes.
# Redundant parts keep this portable to short OS paths.
file(WRITE "${games}/long-source/main.purr" "scene Main { }\n")
string(REPEAT "./" 600 repeated)
set(long_source "../${repeated}maths")
purr("${games}/long-source" ARGS add "${long_source}" EXPECT "added Maths")
file(READ "${games}/long-source/purr.packages" written)
string(REPLACE "\r\n" "\n" written "${written}")
if(NOT written STREQUAL "${long_source}\n")
    message(FATAL_ERROR "adding a long package source didn't preserve it: ${written}")
endif()
purr("${games}/long-source" ARGS schedule . EXPECT "long-source: 0 systems")
purr("${games}/long-source" ARGS add "${long_source}" EXPECT "Maths is already in purr.packages")

# What a package needs builds from its own line, relative to its folder, and so
# does what that needs: Outer needs ../physics, which needs ../maths.
file(WRITE "${games}/outer/purr.packages" "package Outer\n../physics\n")
file(WRITE "${games}/outer/main.purr" "namespace Outer;\n\nsystem Push(mut Physics.Body body)\n{\n    body.velocity.x += 1;\n}\n")
file(WRITE "${games}/game/purr.packages" "../outer\n")
purr("${games}/game" ARGS schedule . EXPECT "stage 1  Physics.Integrate" "Outer.Push" "Fall")
file(WRITE "${games}/game/purr.packages" "../physics\n../maths\n../outer\n")
purr("${games}/game" ARGS schedule . EXPECT "stage 1  Physics.Integrate" "Outer.Push" "Fall")

# What's wrong with a game's packages.
file(WRITE "${games}/game/purr.packages" "../physics\n../maths\n../nothing\n")
file(MAKE_DIRECTORY "${games}/nothing")
purr("${games}/game" ARGS schedule . FAILS EXPECT "purr.packages:3: error: ../nothing isn't a package: it has no purr.packages")
file(WRITE "${games}/game/purr.packages" "../physics\n../maths\npurr 99.1\n")
purr("${games}/game" ARGS schedule . FAILS EXPECT "error: this needs purr 99.1 or newer")
file(WRITE "${games}/game/purr.packages" "../physics\n../maths\n")
file(WRITE "${games}/maths/main.purr" "namespace Maths;\n\nscene Main { }\n")
purr("${games}/game" ARGS schedule . FAILS EXPECT "package Maths can't declare Main: only the game can")
file(WRITE "${games}/maths/main.purr" "struct Pair { float a; }\n")
purr("${games}/game" ARGS schedule . FAILS EXPECT "package Maths must declare everything in its namespace, Maths")
file(REMOVE "${games}/maths/main.purr")

# Adding a package checks its metadata before changing the game's file.
file(WRITE "${games}/invalid/purr.packages" "# Keep the game's file.\n")
file(WRITE "${games}/bad-package/purr.packages" "package Broken\nthis has three words\n")
purr("${games}/invalid" ARGS add ../bad-package FAILS
    EXPECT "purr.packages:2: error: this line has more than two words" WITHOUT "purr: added")
file(READ "${games}/invalid/purr.packages" unchanged)
string(REPLACE "\r\n" "\n" unchanged "${unchanged}")
if(NOT unchanged STREQUAL "# Keep the game's file.\n")
    message(FATAL_ERROR "adding invalid package metadata changed purr.packages: ${unchanged}")
endif()

# An unusable package graph fails with its diagnostic, at the line of the
# package that needs what's wrong, in add and in update alike.
file(WRITE "${games}/dependencies/main.purr" "scene Main { }\n")
file(WRITE "${games}/parent/purr.packages" "package Parent\n../child\n")
purr("${games}/dependencies" ARGS add ../parent FAILS
    EXPECT "parent/purr.packages:2: error: ../child isn't a folder" WITHOUT "Parent needs")
expect_exact("${games}/dependencies/purr.packages" "../parent\n")
purr("${games}/dependencies" ARGS add ../parent FAILS
    EXPECT "Parent is already in purr.packages" "purr.packages:2: error: ../child isn't a folder")
purr("${games}/dependencies" ARGS update FAILS EXPECT "purr.packages:2: error: ../child isn't a folder")
file(WRITE "${games}/child/purr.packages" "package Child\nthis has three words\n")
purr("${games}/dependencies" ARGS update FAILS EXPECT "purr.packages:2: error: this line has more than two words")
file(WRITE "${games}/child/purr.packages" "package Child\n")
purr("${games}/dependencies" ARGS update EXPECT "no git packages to update")
purr("${games}/dependencies" ARGS schedule . EXPECT "dependencies: 0 systems")

# ---------------------------------------------------------------------------
# Packages from git

# One of git's packet lines: its length in four hex digits, then the text.
function(packet out text)
    string(LENGTH "${text}" n)
    math(EXPR n "${n} + 4" OUTPUT_FORMAT HEXADECIMAL)
    string(SUBSTRING "${n}" 2 -1 hex)
    string(LENGTH "${hex}" digits)
    while(digits LESS 4)
        string(PREPEND hex "0")
        math(EXPR digits "${digits} + 1")
    endwhile()
    set(${out} "${${out}}${hex}${text}" PARENT_SCOPE)
endfunction()

# A repository in the mirror: its default branch is the first ref.
function(repository repo)
    set(refs "")
    packet(refs "# service=git-upload-pack\n")
    string(APPEND refs "0000")
    list(GET ARGN 1 head)
    packet(refs "${head} HEAD\n")
    list(LENGTH ARGN n)
    math(EXPR last "${n} - 1")
    foreach(i RANGE 0 ${last} 2)
        math(EXPR j "${i} + 1")
        list(GET ARGN ${i} name)
        list(GET ARGN ${j} commit)
        packet(refs "${commit} ${name}\n")
    endforeach()
    string(APPEND refs "0000")
    # Lengths count "\n" as one byte, which file(WRITE) would make "\r\n" on Windows.
    file(CONFIGURE OUTPUT "${mirror}/${repo}/refs" CONTENT "${refs}" @ONLY NEWLINE_STYLE LF)
endfunction()

# An archive of `repo` at `commit`, of the files in `folder`, in one folder
# of its own as hosts make them.
function(commit repo commit folder)
    get_filename_component(name "${repo}" NAME)
    set(top "${WORK}/archives/${name}-${commit}")
    file(COPY "${folder}/" DESTINATION "${top}")
    file(MAKE_DIRECTORY "${mirror}/${repo}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar czf "${mirror}/${repo}/${commit}.tar.gz" "${name}-${commit}"
        WORKING_DIRECTORY "${WORK}/archives" RESULT_VARIABLE code)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "couldn't make the archive of ${repo} at ${commit}")
    endif()
endfunction()

set(M1 "1111111111111111111111111111111111111111")
set(P1 "2222222222222222222222222222222222222222")
set(P2 "3333333333333333333333333333333333333333")
set(P3 "4444444444444444444444444444444444444444")
set(N1 "5555555555555555555555555555555555555555")
set(M2 "6666666666666666666666666666666666666666")

set(src "${WORK}/sources")
file(WRITE "${src}/maths/purr.packages" "package Maths\n")
file(COPY "${games}/maths/step.purr" DESTINATION "${src}/maths")
commit(github.com/test/maths ${M1} "${src}/maths")
# A later Maths, with a system that says which one a game built
file(WRITE "${src}/maths/tick.purr" "namespace Maths;\n\nsingleton Ticks\n{\n    int count;\n}\n\nsystem Tick(mut Ticks ticks)\n{\n    ticks.count += 1;\n}\n")
commit(github.com/test/maths ${M2} "${src}/maths")
file(REMOVE "${src}/maths/tick.purr")
repository(github.com/test/maths refs/heads/main ${M1})

# Physics in a folder of its repository, needing Maths from git.
file(WRITE "${src}/physics/packages/physics/purr.packages" "package Physics\ngithub.com/test/maths ${M1}\n")
file(COPY "${games}/physics/body.purr" DESTINATION "${src}/physics/packages/physics")
commit(github.com/test/physics ${P1} "${src}/physics")
file(WRITE "${src}/physics/packages/physics/later.purr" "namespace Physics;\n\nsystem Settle(mut Body body)\n{\n    body.velocity *= 0.5;\n}\n")
commit(github.com/test/physics ${P2} "${src}/physics")
file(WRITE "${src}/physics/packages/physics/purr.packages" "package Physics\npurr 99.0\ngithub.com/test/maths ${M1}\n")
commit(github.com/test/physics ${P3} "${src}/physics")
repository(github.com/test/physics refs/heads/main ${P2} refs/heads/dev ${P3} refs/tags/v1.0.0 ${P1} refs/tags/v1.1.0 ${P2})

file(WRITE "${src}/nothing/README.md" "Not a package\n")
commit(github.com/test/nothing ${N1} "${src}/nothing")
repository(github.com/test/nothing refs/heads/main ${N1})

set(game "${WORK}/git-game")
file(COPY "${games}/game/main.purr" DESTINATION "${game}")
purr("${game}" ARGS add https://github.com/test/nothing.git FAILS EXPECT "github.com/test/nothing isn't a package")
purr("${game}" ARGS add github.com/test/physics//packages/physics@v1
    EXPECT "downloading github.com/test/physics at 3333333333" "added Physics, at 3333333 (v1.1.0)"
           "downloading github.com/test/maths at 1111111111" WITHOUT "which Physics needs")
expect_exact("${game}/purr.packages" "github.com/test/physics//packages/physics@v1 ${P2}\n")
purr("${game}" ARGS schedule . EXPECT "Physics.Integrate" "Physics.Settle")

# Host bindings must be a single valid document even while fetching a pinned dependency.
# Use a fresh cache here so the fetch and its transitive dependency actually run.
set(ENV{PURR_PACKAGES} "${WORK}/binding-cache")
set(stage "${WORK}/stage with spaces")
file(MAKE_DIRECTORY "${stage}")
execute_process(COMMAND "${PURR}" schedule "${stage}" --bindings --project-packages "${game}"
    RESULT_VARIABLE code OUTPUT_VARIABLE api ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "a pinned package could not be bound: ${err}")
endif()
string(JSON entries LENGTH "${api}" declarations)
if(entries LESS 2 OR NOT api MATCHES "Maths.Step" OR NOT api MATCHES "Physics.Body")
    message(FATAL_ERROR "missing transitive declarations: ${api}")
endif()
expect_exact("${game}/purr.packages" "github.com/test/physics//packages/physics@v1 ${P2}\n")
purr("${stage}" ARGS schedule . --project-packages "${stage}/missing" --bindings FAILS EXPECT "can't read the project manifest")
set(ENV{PURR_PACKAGES} "${WORK}/cache")

# The game's line for a package wins over a package's, whatever its commit.
# Two packages needing one at different commits can't both be met: an error
# naming both, until the game lists the one to build. The same commit is one.
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics ${P1}\n../tools\n")
file(WRITE "${WORK}/tools/purr.packages" "package Tools\ngithub.com/test/maths ${M2}\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "tools/purr.packages:2: error: Tools needs github.com/test/maths at 6666666, but Physics needs it at 1111111"
           "choose the commit in"
           "like `github.com/test/maths ${M1}`")
file(APPEND "${game}/purr.packages" "github.com/test/maths ${M2}\n")
purr("${game}" ARGS schedule . EXPECT "downloading github.com/test/maths at 6666666666" "Maths.Tick" "Physics.Integrate")
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics ${P1}\n../tools\n")
file(WRITE "${WORK}/tools/purr.packages" "package Tools\ngithub.com/test/maths ${M1}\n")
purr("${game}" ARGS schedule . EXPECT "Physics.Integrate" WITHOUT "Maths.Tick")
# A package's line from git needs its commit, unless the game lists that package
file(WRITE "${WORK}/tools/purr.packages" "package Tools\ngithub.com/test/maths\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "tools/purr.packages:2: error: github.com/test/maths has no commit"
           "run `purr update` in the package's folder")
file(APPEND "${game}/purr.packages" "github.com/test/maths ${M1}\n")
purr("${game}" ARGS schedule . EXPECT "Physics.Integrate")
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics@v1 ${P2}\n")

# purr update moves a line to the newest commit of what it follows, keeping
# what's around it.
file(WRITE "${game}/purr.packages" "# Packages\ngithub.com/test/physics//packages/physics@v1 ${P1}  # Physics\ngithub.com/test/maths ${M1}\n")
purr("${game}" ARGS update physics EXPECT "Physics 2222222 -> 3333333 (v1.1.0)")
expect_file("${game}/purr.packages" "# Packages\ngithub.com/test/physics//packages/physics@v1 ${P2}  # Physics\n")
purr("${game}" ARGS update EXPECT "Physics is up to date, at 3333333 (v1.1.0)" "Maths is up to date, at 1111111 (main)")
purr("${game}" ARGS update nope FAILS EXPECT "purr.packages has no package called nope" "it has Physics and Maths")

# A line with no commit gets one from purr update, and a package for a newer
# purr says so.
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics@dev\ngithub.com/test/maths ${M1}\n")
purr("${game}" ARGS schedule . FAILS EXPECT "has no commit" "`purr update github.com/test/physics//packages/physics`")
purr("${game}" ARGS update FAILS EXPECT "is at 4444444 (dev)" "Physics needs purr 99.0 or newer")
purr("${game}" ARGS schedule . FAILS EXPECT "Physics needs purr 99.0 or newer")

# A package from git that's gone from this machine comes back by itself.
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics ${P1}\ngithub.com/test/maths ${M1}\n")
file(REMOVE_RECURSE "${WORK}/cache")
purr("${game}" ARGS schedule . EXPECT "downloading github.com/test/physics at 2222222222" "Physics.Integrate")

# A commit is here once the file that says so is, which goes in last. One
# whose download stopped partway has some of its files and not that one: it's
# downloaded again, and what's missing comes.
set(stopped "${WORK}/cache/github.com/test/physics/${P1}")
if(NOT EXISTS "${stopped}/.purr-fetched")
    message(FATAL_ERROR "${stopped} should have .purr-fetched, which says all of its files are there")
endif()
file(REMOVE "${stopped}/.purr-fetched" "${stopped}/packages/physics/body.purr")
purr("${game}" ARGS schedule . EXPECT "downloading github.com/test/physics at 2222222222" "Physics.Integrate")
purr("${game}" ARGS schedule . EXPECT "Physics.Integrate")

# purr fetch downloads what the game builds with, what its packages need
# included, and this machine doesn't have, each at its commit, and builds
# nothing: a build after it needs no network. It writes nothing in the file.
file(REMOVE_RECURSE "${WORK}/cache")
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics ${P1}\n")
purr("${game}" ARGS fetch
    EXPECT "downloading github.com/test/physics at 2222222222" "downloading github.com/test/maths at 1111111111"
           "the game's 2 packages are on this machine" WITHOUT "added")
expect_exact("${game}/purr.packages" "github.com/test/physics//packages/physics ${P1}\n")
purr("${game}" ARGS fetch EXPECT "the game's 2 packages are on this machine" WITHOUT "downloading" "added")
# From here, with no host to download from
set(ENV{PURR_GIT_MIRROR} "${WORK}/no-mirror")
purr("${game}" ARGS schedule . EXPECT "Physics.Integrate" WITHOUT "downloading")
purr("${WORK}" ARGS fetch "${game}" EXPECT "the game's 2 packages are on this machine")
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics ${P2}\ngithub.com/test/maths ${M1}\n")
purr("${game}" ARGS fetch FAILS EXPECT "couldn't download github.com/test/physics at ${P2}")
set(ENV{PURR_GIT_MIRROR} "${mirror}")
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics@main\n")
purr("${game}" ARGS fetch FAILS EXPECT "has no commit")
file(WRITE "${WORK}/no-packages/main.purr" "scene Main { }\n")
purr("${WORK}/no-packages" ARGS fetch EXPECT "purr.packages lists no packages")
purr("${game}" ARGS fetch one two FAILS EXPECT "fetch takes one game folder, or none for the current one")
file(WRITE "${game}/purr.packages" "github.com/test/physics//packages/physics ${P1}\ngithub.com/test/maths ${M1}\n")

# ---------------------------------------------------------------------------
# Packages that come with purr

# They're in purr's installation, <root>/src/packages/<name>, where purr is in
# <root>/bin: this purr goes in one of its own, with three of them and nothing
# to build games with, which purr schedule, add and update don't need.
set(built "${PURR}")
set(install "${WORK}/install")
file(COPY "${PURR}" DESTINATION "${install}/bin")
get_filename_component(purr_name "${PURR}" NAME)
set(PURR "${install}/bin/${purr_name}")
set(builtin "${install}/src/packages")
# The installation's packages/ is where packages from git are kept, where the
# installers put purr: nothing there comes with it.
file(WRITE "${install}/packages/cards/purr.packages" "package Cards\n")
file(WRITE "${builtin}/rolls/purr.packages" "package Rolls\n")
file(WRITE "${builtin}/rolls/sides.purr" "namespace Rolls;\n\nint Sides()\n{\n    return 6;\n}\n")
file(WRITE "${builtin}/dice/purr.packages" "package Dice\nrolls\n")
file(WRITE "${builtin}/dice/die.purr" "namespace Dice;

component Die
{
    int face;
}

system Roll(mut Die die)
{
    die.face += Rolls.Sides();
}
")
# One that names what it needs by a folder, which no game's file could.
file(WRITE "${builtin}/lonely/purr.packages" "package Lonely\n../rolls\n")
file(WRITE "${builtin}/lonely/alone.purr" "namespace Lonely;\n")

set(game "${WORK}/builtin-game")
file(WRITE "${game}/main.purr" "using Dice;

scene Main { }

event(EarlySpawned) Setup(with Main)
{
    Spawn(Die { });
}

system Count(mut Die die)
{
    die.face += 1;
}
")

# purr add writes the name alone, in lower case however it's typed, and adds
# what the package needs.
purr("${game}" ARGS add Dice EXPECT "added Dice, which comes with purr" WITHOUT "rolls")
expect_exact("${game}/purr.packages" "dice\n")
purr("${game}" ARGS schedule . EXPECT "stage 1  Dice.Roll" "stage 2  Count")
file(APPEND "${game}/purr.packages" "rolls\n")
purr("${game}" ARGS add dice EXPECT "Dice is already in purr.packages, on line 1" WITHOUT "purr update")
purr("${game}" ARGS schedule . EXPECT "stage 1  Dice.Roll" "stage 2  Count")

# purr update leaves those lines alone, and says nothing about them.
purr("${game}" ARGS update EXPECT "purr.packages has no git packages to update" WITHOUT "Dice" "Rolls")
purr("${game}" ARGS add github.com/test/maths EXPECT "added Maths, at 1111111 (main)")
purr("${game}" ARGS update EXPECT "Maths is up to date, at 1111111 (main)" WITHOUT "Dice" "Rolls")
expect_file("${game}/purr.packages" "dice\nrolls\ngithub.com/test/maths ${M1}\n")
purr("${game}" ARGS update dice EXPECT "Dice is built in; update purr to update it")
purr("${game}" ARGS schedule . EXPECT "stage 1  Dice.Roll" "stage 2  Count")

# A name no package has: those there are, and the one that's close.
purr("${game}" ARGS add dise FAILS
    EXPECT "there's no built-in package called dise" "did you mean 'dice'? It comes with dice, lonely and rolls")
purr("${game}" ARGS add cards FAILS EXPECT "there's no built-in package called cards")
file(WRITE "${game}/purr.packages" "dice\nrolls\nnope\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:3: error: no package called nope comes with this purr" "it comes with dice, lonely and rolls")
# A folder of that name beside the game is one only as a path.
file(WRITE "${game}/shared/purr.packages" "package Shared\n")
file(WRITE "${game}/purr.packages" "dice\nrolls\nshared\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:3: error: no package called shared comes with this purr"
           "a folder is written as a path, like ./shared")
file(WRITE "${game}/purr.packages" "dice\nrolls\n./shared\n")
purr("${game}" ARGS schedule . EXPECT "stage 1  Dice.Roll")

# It's the version this purr came with: no commit, and nothing to follow.
file(WRITE "${game}/purr.packages" "dice ${M1}\nrolls\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:1: error: a package that comes with purr needs no commit"
           "write just `dice` to use the version that came with this purr")
file(WRITE "${game}/purr.packages" "dice@v1\nrolls\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:1: error: a package that comes with purr has no branch or version to pick")
purr("${game}" ARGS add rolls@v1 FAILS EXPECT "a built-in package can't follow a branch or version")

# What it needs, it names as a game does.
file(WRITE "${game}/purr.packages" "lonely\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "a package that comes with purr can't use a folder on this machine (../rolls)")

# purr eject copies a package into the game's packages/ folder and makes its
# line that folder, with what's around it kept: the game builds with the copy,
# which is its own to change.
file(WRITE "${game}/purr.packages" "dice # the dice\nrolls\ngithub.com/test/maths ${M1}\n")
file(WRITE "${builtin}/dice/.purr/work" "purr's own")
file(WRITE "${builtin}/dice/art/pips.txt" "six")
purr("${game}" ARGS eject Dice
    EXPECT "Dice is now in packages/dice" "updating purr no longer updates it")
expect_file("${game}/purr.packages" "./packages/dice # the dice\nrolls\ngithub.com/test/maths ${M1}\n")
expect_file("${game}/packages/dice/purr.packages" "package Dice\nrolls\n")
expect_file("${game}/packages/dice/art/pips.txt" "six")
if(EXISTS "${game}/packages/dice/.purr")
    message(FATAL_ERROR "purr eject copied the .purr folder, which is purr's own work")
endif()
file(APPEND "${game}/packages/dice/die.purr" "\nsystem Reroll(mut Die die)\n{\n    die.face += 1;\n}\n")
purr("${game}" ARGS schedule . EXPECT "Dice.Roll" "Dice.Reroll" "Count")
purr("${game}" ARGS eject dice EXPECT "Dice is already a local folder (./packages/dice)")
# One from git: its commit goes with its source
purr("${game}" ARGS eject maths
    EXPECT "Maths is now in packages/maths" "`purr update` no longer updates it")
expect_file("${game}/purr.packages" "./packages/dice # the dice\nrolls\n./packages/maths\n")
expect_file("${game}/packages/maths/purr.packages" "package Maths")
if(EXISTS "${game}/packages/maths/.purr-fetched")
    message(FATAL_ERROR "purr eject copied .purr-fetched, which says a download is whole")
endif()
purr("${game}" ARGS schedule . EXPECT "Dice.Roll" "Dice.Reroll" "Count")
purr("${game}" ARGS update EXPECT "purr.packages has no git packages to update")
# A folder in the way is left alone, and so is the file
file(WRITE "${game}/packages/rolls/mine.txt" "kept")
purr("${game}" ARGS eject rolls FAILS EXPECT "packages/rolls already exists, so Rolls wasn't copied")
expect_file("${game}/purr.packages" "./packages/dice # the dice\nrolls\n./packages/maths\n")
expect_file("${game}/packages/rolls/mine.txt" "kept")
purr("${game}" ARGS eject cards FAILS
    EXPECT "purr.packages has no package called cards" "add it first with `purr add cards`")
purr("${game}" ARGS eject FAILS EXPECT "eject takes the name of one of the game's packages")
file(REMOVE_RECURSE "${game}/packages" "${builtin}/dice/.purr" "${builtin}/dice/art")

# They're the installation's: the purr the build made, where it was built, has neither.
file(WRITE "${game}/purr.packages" "dice\nrolls\n")
purr("${game}" ARGS schedule . EXPECT "stage 1  Dice.Roll" "stage 2  Count")
set(PURR "${built}")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:1: error: no package called dice comes with this purr")

# ---------------------------------------------------------------------------
# #if lines: which packages a build has, by its symbols

set(game "${WORK}/conditions")
file(WRITE "${game}/main.purr" "scene Main { }\n")
foreach(name Steam Ours Extra)
    string(TOLOWER "${name}" folder)
    file(WRITE "${game}/../conditions-${folder}/purr.packages" "package ${name}\n")
    file(WRITE "${game}/../conditions-${folder}/poll.purr"
        "namespace ${name};\n\nsingleton Polls\n{\n    int count;\n}\n\nsystem Poll(mut Polls polls)\n{\n    polls.count += 1;\n}\n")
endforeach()
file(WRITE "${game}/purr.packages" "# if this were a directive, it would say so
#if STEAM   # Valve's
../conditions-steam
#elif DEMO && !DEBUG
../conditions-extra
#else
../conditions-ours
#endif
")
# No symbol but DEBUG: the #else's. A symbol the command line names: its branch. --release has no DEBUG.
purr("${game}" ARGS schedule . EXPECT "Ours.Poll" WITHOUT "Steam.Poll" "Extra.Poll")
purr("${game}" ARGS schedule . --define STEAM EXPECT "Steam.Poll" WITHOUT "Ours.Poll" "Extra.Poll")
purr("${game}" ARGS schedule . --define STEAM=480 EXPECT "Steam.Poll" WITHOUT "Ours.Poll" "Extra.Poll") # With a value, defined
purr("${game}" ARGS schedule . --define DEMO EXPECT "Ours.Poll" WITHOUT "Steam.Poll" "Extra.Poll")
purr("${game}" ARGS schedule . --release --define DEMO EXPECT "Extra.Poll" WITHOUT "Steam.Poll" "Ours.Poll")
purr("${game}" ARGS schedule . --release --define DEMO --define STEAM EXPECT "Steam.Poll" WITHOUT "Ours.Poll" "Extra.Poll")
# A package's own symbol follows the build's packages
file(WRITE "${game}/main.purr" "scene Main { }\n#if PACKAGE_STEAM\nsystem OnSteam(mut Steam.Polls polls)\n{\n    polls.count += 2;\n}\n#endif\n")
purr("${game}" ARGS schedule . WITHOUT "OnSteam")
purr("${game}" ARGS schedule . --define STEAM EXPECT "OnSteam")
# Nested, and the same package in two branches, which are never one build's
file(WRITE "${game}/purr.packages" "#if !STEAM
#if DEBUG
../conditions-ours
#else
../conditions-extra
#endif
#else
../conditions-ours
../conditions-steam
#endif
")
purr("${game}" ARGS schedule . EXPECT "Ours.Poll" WITHOUT "Steam.Poll" "Extra.Poll")
purr("${game}" ARGS schedule . --release EXPECT "Extra.Poll" WITHOUT "Steam.Poll" "Ours.Poll")
purr("${game}" ARGS schedule . --release --define STEAM EXPECT "Steam.Poll" "Ours.Poll" WITHOUT "Extra.Poll")
# In one build, twice is twice
file(WRITE "${game}/purr.packages" "../conditions-ours\n#if DEBUG\n../conditions-ours\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:3: error: ../conditions-ours is listed twice")
purr("${game}" ARGS schedule . --release EXPECT "Ours.Poll")
# What's wrong with the lines themselves
file(WRITE "${game}/purr.packages" "#if STEAM\n../conditions-steam\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:1: error: this #if never ends" "add a `#endif` line")
file(WRITE "${game}/purr.packages" "../conditions-ours\n#else\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:2: error: this #else has no #if before it")
file(WRITE "${game}/purr.packages" "#if STEAM &&\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:1: error: the condition is missing")
file(WRITE "${game}/purr.packages" "#if STEAM DEMO\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:1: error: unexpected 'DEMO' after the condition")
# A value is code's to read, never a condition's: compared, compared beside a symbol given one, or as C reads it
file(WRITE "${game}/purr.packages" "#if STEAM == 480\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . --define STEAM=480 FAILS
    EXPECT "purr.packages:1: error: conditions check whether symbols are defined, not their values, so this can't compare '480'")
file(WRITE "${game}/purr.packages" "#if STEAM == DEMO\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . --define STEAM=480 FAILS
    EXPECT "purr.packages:1: error: 'STEAM' has a value in this build, but conditions only check whether a symbol is defined")
# With no values, the two are compared as ever: both defined, or not
purr("${game}" ARGS schedule . --define STEAM WITHOUT "Steam.Poll")
purr("${game}" ARGS schedule . --define STEAM --define DEMO EXPECT "Steam.Poll")
file(WRITE "${game}/purr.packages" "#if STEAM > 400\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:1: error: conditions check whether symbols are defined, not their values, so this can't compare '> 400'")
file(WRITE "${game}/purr.packages" "#if defined(STEAM)\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:1: error: write the symbol's name alone: '#if STEAM', not 'defined(STEAM)'")
file(WRITE "${game}/purr.packages" "#if PACKAGE_OURS\n../conditions-steam\n#endif\n../conditions-ours\n")
purr("${game}" ARGS schedule . FAILS
    EXPECT "purr.packages:1: error: 'PACKAGE_OURS' comes from this file's packages, so a condition here can't use it")
file(WRITE "${game}/purr.packages" "#if PURR_NEWER\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:1: error: 'PURR_NEWER' isn't a symbol Purr knows")
file(WRITE "${game}/purr.packages" "#if PURR_0_0_OR_NEWER\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . EXPECT "Steam.Poll")
file(WRITE "${game}/purr.packages" "#ifdef STEAM\n../conditions-steam\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:1: error: `#ifdef` isn't supported here" "write `#if SYMBOL`")
file(WRITE "${game}/purr.packages" "#if STEAM\n../conditions-steam\n#else\n#elif DEMO\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:4: error: this #elif comes after the #else of the #if on line 1")
file(WRITE "${game}/purr.packages" "#if DEBUG\npurr 0.1\n#endif\n")
purr("${game}" ARGS schedule . FAILS EXPECT "purr.packages:2: error: a `purr` line can't be inside an #if")

# The commands keep every line, a build's or not: update moves them, fetch
# downloads them, eject finds them, and add sees them listed
file(WRITE "${game}/main.purr" "scene Main { }\n")
file(WRITE "${game}/purr.packages" "#if STEAM\ngithub.com/test/maths ${M1}\n#endif\n")
purr("${game}" ARGS update EXPECT "Maths is up to date, at 1111111 (main)")
purr("${game}" ARGS update maths EXPECT "Maths is up to date, at 1111111 (main)")
purr("${game}" ARGS add github.com/test/maths EXPECT "Maths is already in purr.packages, on line 2")
file(REMOVE_RECURSE "${WORK}/cache/github.com/test/maths")
purr("${game}" ARGS fetch EXPECT "the game's 1 package is on this machine")
if(NOT EXISTS "${WORK}/cache/github.com/test/maths/${M1}/.purr-fetched")
    message(FATAL_ERROR "purr fetch left a package an #if leaves out of this build to another build's network")
endif()
# A package's lines that another build has, too
file(WRITE "${game}/../conditions-kit/purr.packages" "package Kit\n#if STEAM\ngithub.com/test/maths ${M1}\n#endif\n")
file(WRITE "${game}/purr.packages" "../conditions-kit\n")
file(REMOVE_RECURSE "${WORK}/cache/github.com/test/maths")
purr("${game}" ARGS fetch EXPECT "downloading github.com/test/maths at 1111111111" "the game's 1 package is on this machine")
file(WRITE "${game}/purr.packages" "#if STEAM\ngithub.com/test/maths ${M1}\n#endif\n")
purr("${game}" ARGS eject maths EXPECT "Maths is now in packages/maths")
expect_file("${game}/purr.packages" "#if STEAM\n./packages/maths\n#endif\n")

# Authored trees are part of the same game/package source discovery, even unused.
file(WRITE "${game}/Enemy.tprefab" "prefab Enemy { MissingComponent; }\n")
purr("${game}" ARGS schedule . FAILS EXPECT "no component 'MissingComponent' is declared")
file(WRITE "${game}/Enemy.tprefab" "prefab Enemy { Transform; entity Child { Transform; } }\n")
purr("${game}" ARGS schedule .)
file(REMOVE "${game}/Enemy.tprefab")

# ---------------------------------------------------------------------------
# `purr = <version>` in a game's purr.packages named the one purr that built it, which another purr fetched. This
# purr builds a game with itself: the line is an error that says so, from every command that reads the file, which
# is left as it was. `purr 0.0`, the oldest purr a game builds with, stays.
set(pinned "${WORK}/pinned")
file(MAKE_DIRECTORY "${pinned}" "${WORK}/shared")
file(WRITE "${WORK}/shared/purr.packages" "package Shared\n")
file(WRITE "${pinned}/main.purr" "scene Main { }\n")
file(WRITE "${pinned}/purr.packages" "# Ours\npurr 0.0  # the oldest\n../shared\n")
purr("${pinned}" ARGS schedule . EXPECT "pinned: 0 systems")
set(lines "# Ours\npurr = 0.5.0-nightly.12 # everyone's\n../shared\n")
file(WRITE "${pinned}/purr.packages" "${lines}")
foreach(command "schedule;." "fetch" "update" "add;../shared" "eject;Shared")
    purr("${pinned}" ARGS ${command} FAILS
        EXPECT "purr.packages:2: error: `purr = <version>` isn't supported" "remove the line, or write the oldest version it builds with, like `purr 0.5`"
        WITHOUT "purr upgrade" "purr pin")
endforeach()
expect_exact("${pinned}/purr.packages" "${lines}")
# A channel's name, and the line anywhere in the file, are the same line
file(WRITE "${pinned}/purr.packages" "../shared\n  purr\t=  nightly\n")
purr("${pinned}" ARGS schedule . FAILS EXPECT "purr.packages:2: error: `purr = <version>` isn't supported")
# Nothing else that starts with the word is
file(WRITE "${pinned}/purr.packages" "purr 0.0\n../shared\n")
purr("${pinned}" ARGS schedule . EXPECT "pinned: 0 systems")
purr("${pinned}" ARGS pin 0.5.0 FAILS EXPECT "unknown command 'pin'")
expect_exact("${pinned}/purr.packages" "purr 0.0\n../shared\n")

# The host can stage an empty game and take all shared helpers from the project's
# packages. Source locations, methods and generics let every host report omissions.
set(api "${WORK}/binding")
file(MAKE_DIRECTORY "${api}/project" "${api}/stage" "${api}/combat")
file(WRITE "${api}/project/purr.packages" "../combat\n")
file(WRITE "${api}/combat/purr.packages" "package Combat\n")
set(shared "${api}/combat/file.purr")
file(WRITE "${shared}" [=[namespace Combat;
struct Stats { int hp; bool Alive() { return hp > 0; } }
int Damage(int x) { return x; }
T Identity<T>(T a) { return a; }
struct Pair<T> { T a; T b; }
enum Kind { Normal, Heavy = 5 }
]=])
set(binding_args schedule stage --project-packages project)
purr("${api}" ARGS ${binding_args} --bindings EXPECT
     "\"name\": \"Combat.Stats\"" "\"methods\": [\"Alive\"]" "\"package\": \"Combat\""
     "\"generic\": true" "\"values\": [0, 5]" "\"name\": \"x\", \"type\": \"int\", \"line\": 3, \"column\": 12")
purr("${api}" ARGS ${binding_args} --bindings-csharp EXPECT
     "Combat.Stats: C# can't have the method 'Alive'" "Combat.Identity: C# can't have a generic one"
     "Combat.Pair: C# can't have a generic one" "public static int Damage(")

# Godot's C# types apply inside containers too. What C# can't have says why where a script uses it,
# and an error in the library doesn't break the last good generated assembly and the IDE's completions.
file(WRITE "${shared}" "namespace Combat; struct Route { List<float3> nodes; Rect area; }")
purr("${api}" ARGS ${binding_args} --bindings-csharp --write api.cs)
expect_file("${api}/api.cs" "global::System.Collections.Generic.List<global::Godot.Vector3>" "global::Godot.Rect2")
file(READ "${api}/api.cs" previous_api)
file(WRITE "${shared}" "namespace Combat; int Hit() { return Missing(); }")
purr("${api}" ARGS ${binding_args} --bindings-csharp --write api.cs FAILS EXPECT "file.purr:1:" "Missing")
expect_exact("${api}/api.cs" "${previous_api}")
function(refuse_shared text error)
    file(WRITE "${shared}" "namespace Combat; ${text} int Rest() { return 1; }")
    purr("${api}" ARGS ${binding_args} --bindings-csharp --write api.cs)
    expect_file("${api}/api.cs" "${error}" "public static int Rest()")
endfunction()
file(WRITE "${shared}" "namespace Combat; enum Combat { Normal, Heavy } int Hit() { return 1; }") # Its functions' class would have the enum's name
purr("${api}" ARGS ${binding_args} --bindings-csharp --write api.cs)
expect_file("${api}/api.cs" "public enum Combat" "Combat.Combat: C# can't have the functions of a namespace beside its enum 'Combat'")
refuse_shared("int Combat() { return 1; }" "Combat.Combat: C# can't have it beside the namespace Combat")
refuse_shared("struct Combat { int Value; } int Value() { return 1; }" "Combat.Value: C# can't have two of the name 'Value'")
refuse_shared("struct Stats { int Stats; }" "Combat.Stats: C# can't have the field 'Stats' in a type of that name")
refuse_shared("enum Kind { value__ }" "Combat.Kind: C# has 'value__' for itself")
refuse_shared("struct Stats { int[2][3] cells; }" "Combat.Stats: C# can't have the field 'cells'")
refuse_shared("int Get(Time t) { return 1; }" "Combat.Get: C# can't have the parameter 't'")
refuse_shared("int Hit(int[2] x) { return x[0]; } int Hit(int[3] x) { return x[0]; }" "Combat.Hit: C# can't have two of the name 'Hit' that take the same types")
file(REMOVE "${api}/combat/purr.packages")
purr("${api}" ARGS ${binding_args} --bindings FAILS EXPECT "purr.packages")
