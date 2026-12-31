#!/usr/bin/env bash
# Runs inside game-ci's Unity editor image (unityci/editor:ubuntu-<version>-base-4) for Validate
# (.github/workflows/validate.yml), the checkout as its working folder, Node from the runner on
# PATH:
#
#   unity-image.sh purr                       a purr built and installed in build/purr, packed as build/purr.tar.gz:
#                                             built in the image, so it runs on the image's C library
#   unity-image.sh test <project> <editor> [<part>]  Unity activated with the organization's license, unity/tests/run.mjs
#                                             run on unity/<project> (its --part of the tests), and the seat given back
#   unity-image.sh player <project> <editor>  the same with unity/tests/players.mjs: the project's Linux player, built,
#                                             run on a screen nobody sees, and held to the editor's match
#   unity-image.sh install <editor> <from> <to>  the package as a release gives it, in a new project
#                                             (unity/tests/install.mjs): from build/package-repository, a git repository
#                                             with the tags <from> and <to>, and build/archives, their purrs
#
# The image has the editor and little else: each step installs what it needs, and clang (purr has none inside and
# builds a game with the machine's).
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive

source .github/editor-tools.sh

purr() {
    install_editor_tools ninja-build ccache python3-pip
    python3 -m pip install -q --break-system-packages 'cmake~=3.31' 2>/dev/null || python3 -m pip install -q 'cmake~=3.31'
    export CMAKE_C_COMPILER_LAUNCHER=ccache CMAKE_CXX_COMPILER_LAUNCHER=ccache CCACHE_DIR="$PWD/build/ccache" \
        CCACHE_MAXSIZE=500M CCACHE_COMPILERCHECK=content
    cmake --preset release -B build/stage/unity
    cmake --build build/stage/unity --target purr_cli purrls purr_platform
    rm -rf build/purr
    cmake --install build/stage/unity --prefix "$PWD/build/purr" --component purr
    build/purr/bin/purr --version
    # The engine and the physics compiled for editors, as a release has them (cmake/package.cmake), so that no project
    # below compiles them again. An editor's image with another clang doesn't take them, and compiles its own
    rm -rf build/editor-libraries
    mkdir -p build/editor-libraries build/purr/lib
    (cd build/editor-libraries && ../purr/bin/purr --precompile-editor "$LLVM_ROOT/bin/llvm-ar" > made.txt) || { cat build/editor-libraries/made.txt; exit 1; }
    mv build/editor-libraries/editor build/purr/lib/editor
    tar -C build -czf build/purr.tar.gz purr
}

# game-ci's way with a Personal license (unity-builder v4): the serial the license file holds, activated with the
# account on a machine id of this run's own, and given back at the end
activate() {
    local name serial attempt
    for name in UNITY_LICENSE UNITY_EMAIL UNITY_PASSWORD; do
        if [ -z "${!name:-}" ]; then
            echo "::error::The secret $name isn't set: Unity's projects need the organization's UNITY_LICENSE, UNITY_EMAIL and UNITY_PASSWORD"
            exit 1
        fi
    done
    serial=$(node -e '
        const l = process.env.UNITY_LICENSE, key = "<DeveloperData Value=\"";
        const at = l.indexOf(key);
        if (at < 0) { console.error("UNITY_LICENSE has no serial in it: it is not a Unity license file (.ulf)"); process.exit(1); }
        const from = at + key.length;
        process.stdout.write(Buffer.from(l.slice(from, l.indexOf("\"/>", from)), "base64").toString("binary").slice(4));
    ')
    echo "::add-mask::$serial"
    dbus-uuidgen > /etc/machine-id && mkdir -p /var/lib/dbus && ln -sf /etc/machine-id /var/lib/dbus/machine-id
    mkdir -p /tmp/BlankProject/Assets
    for attempt in 1 2 3 4 5; do
        # Its log has the command line, credentials and all: only the licensing's lines are said, which GitHub masks too
        if /opt/unity/Editor/Unity -batchmode -nographics -quit -logFile - -serial "$serial" -username "$UNITY_EMAIL" \
            -password "$UNITY_PASSWORD" -projectPath /tmp/BlankProject > /tmp/activation.log 2>&1; then
            trap give_back EXIT
            return 0
        fi
        echo "::warning::Unity's activation failed (attempt $attempt of 5); trying again in $((attempt * 20)) seconds"
        grep -i -E 'licens|activat|error' /tmp/activation.log | grep -v -e '^-' | tail -n 20 || true
        sleep $((attempt * 20))
    done
    echo "::error::Unity couldn't be activated with the organization's license (the lines above are its log's last)"
    exit 1
}

give_back() {
    /opt/unity/Editor/Unity -batchmode -nographics -quit -logFile /dev/null -returnlicense -username "$UNITY_EMAIL" \
        -password "$UNITY_PASSWORD" -projectPath /tmp/BlankProject > /dev/null 2>&1 || true
}

# An editor ready for the harness: a purr, the tools it builds with and whatever else is named, and a license
ready() {
    local editor=$1
    shift
    install_editor_tools "$@"
    rm -rf build/purr
    tar -C build -xzf build/purr.tar.gz
    build/purr/bin/purr --version
    # The harness reads the editor's version from a folder named for it, as Unity Hub installs one
    mkdir -p "/opt/editors/$editor"
    ln -sfn /opt/unity/Editor "/opt/editors/$editor/Editor"
    activate
}

test_project() {
    local project=$1 editor=$2 part=${3:-}
    ready "$editor"
    # Identities rebuilds the game repeatedly in EditMode. On slower hosts the
    # last scene tests can still be running at 60 minutes. The job caps all launches at 120.
    local limit=3600
    if [[ "$project" == Identities ]]; then limit=5400; fi
    node unity/tests/run.mjs --editor "/opt/editors/$editor/Editor/Unity" --purr "$PWD/build/purr/bin/purr" \
        --purrnet "$PWD/build/PurrNet/Assets/PurrNet" --project "unity/$project" --work "$PWD/build/unity-work" --limit "$limit" ${part:+--part "$part"}
    if [ -f "build/unity-work/$editor/$project/Assets/.purr/native-debug/editor-engine.check" ]; then
        echo "unity tests: the engine came compiled with purr"
    else
        echo "unity tests: the engine was compiled here, as this image's clang isn't the one of purr's job"
    fi
}

test_player() {
    local project=$1 editor=$2
    if [ "$project" != Identities ]; then
        echo "unity/tests/players.mjs builds the Identities project's player, and not $project's" >&2
        exit 2
    fi
    local backend=mono
    if [ "${editor%%.*}" -ge 7000 ]; then backend=coreclr; fi # Unity 7 has no Mono player
    ready "$editor" xvfb xauth libgl1 libgl1-mesa-dri libxcursor1 libxrandr2 libxinerama1 libxi6
    node unity/tests/players.mjs --target linux --backend "$backend" --editor "/opt/editors/$editor/Editor/Unity" --purr "$PWD/build/purr/bin/purr" \
        --purrnet "$PWD/build/PurrNet/Assets/PurrNet" --work "$PWD/build/unity-work" --limit 1800
}

# The package alone, as its user has it: git, which Unity installs it with, and no compiler
test_install() {
    local editor=$1 from=$2 to=$3
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends git ca-certificates > /dev/null
    git config --global --add safe.directory '*' # The runner's user made the repository, and this is root
    mkdir -p "/opt/editors/$editor"
    ln -sfn /opt/unity/Editor "/opt/editors/$editor/Editor"
    activate
    # A release before the package was for this Unity can't be gone back to
    local steps=new,open oldest
    oldest=$(git -C build/package-repository show "$from:package.json" | sed -nE 's/.*"unity": "([0-9]+)\..*/\1/p')
    if [ "${editor%%.*}" -lt "${oldest:-0}" ]; then steps=new; fi
    node unity/tests/install.mjs --editor "/opt/editors/$editor/Editor/Unity" --work "$PWD/build/unity-work" \
        --repository "git+file://$PWD/build/package-repository" --archives "$PWD/build/archives" \
        --from "$from" --to "$to" --only "$steps"
}

case "${1:-}" in
    purr) purr ;;
    test) test_project "$2" "$3" "${4:-}" ;;
    player) test_player "$2" "$3" ;;
    install) test_install "$2" "$3" "$4" ;;
    *) echo "unity-image.sh purr | test <project> <editor> [<part>] | player <project> <editor> | install <editor> <from> <to>" >&2; exit 2 ;;
esac
