#!/usr/bin/env bash
# The checkout is read-only except build/ and the bridge fixtures' .purr caches (validate.yml mounts one for each). Node is in /opt/node.
set -euo pipefail

case "${1:-}" in
    smoke) engine= ;;
    editor) engine=/home/ue4/UnrealEngine ;;
    *) echo "unreal-image.sh smoke | editor [all | editor | demo | package]" >&2; exit 2 ;;
esac
# On several machines each runs a part, and the tests that need no engine are smoke's
part="${2:-all}"
case "$part" in
    smoke) native=yes tests= ;;
    all) native=yes tests='editor|demo|package' ;;
    editor|demo|package) native=no tests=$part ;;
    play-[123]) native=no tests=editor; export PURR_UNREAL_SHARE="${part#play-}/3" ;; # The editor's part again, in four
    pressed) native=no tests=editor; export PURR_UNREAL_SHARE=rest ;;
    *) echo "There is no part $part: the parts are all, editor (or play-1, play-2, play-3 and pressed), demo and package" >&2; exit 2 ;;
esac

if (( EUID == 0 )); then
    export DEBIAN_FRONTEND=noninteractive
    source .github/editor-tools.sh
    install_editor_tools ninja-build python3-venv g++ xvfb xauth
    python3 -m venv /opt/cmake
    /opt/cmake/bin/pip install -q 'cmake~=3.31'
    # Epic's image provides ue4. Use the same non-root layout on plain Ubuntu.
    if [[ $1 == smoke ]]; then useradd -m ue4; fi
    chown ue4 build
    exec sudo -H -u ue4 env PATH="/opt/node/bin:/opt/cmake/bin:$PATH" LLVM_ROOT="$LLVM_ROOT" \
        PURR_HIDDEN=1 PURR_EXTERNAL_DIRS= PURR_UNREAL_COMPILERS=4 UNREAL_VERSION="${UNREAL_VERSION:-5.8}" \
        bash .github/unreal-image.sh "$1" "$part"
fi

git config --global --add safe.directory "$PWD"
if [[ -n $engine ]]; then
    # A missing engine must never turn a requested editor run into just the native tests.
    node -e 'const {MajorVersion, MinorVersion} = JSON.parse(require("fs").readFileSync(process.argv[1]));
        const found = `${MajorVersion}.${MinorVersion}`, wanted = process.argv[2];
        if (found !== wanted) throw Error(`Expected Unreal Engine ${wanted}, found ${found}`);' \
        "$engine/Engine/Build/Build.version" "$UNREAL_VERSION"
fi

purr="$PWD/build/unreal-purr"
cmake --preset release "-DPURR_TEST_INSTALLATION=$purr" "-DPURR_UNREAL=$engine"
cmake --build --preset release --target purr_cli purrls purr_platform purrc purr_unreal purr_unreal_bridge
cmake --install build/release --prefix "$purr" --component purr > build/unreal-install.log
# The web's part too, as a release has it: packaging makes a build's replay file, which is a web build
cmake --preset web-package
cmake --build --preset web-package --target purr_platform
cmake --install build/web-package --prefix "$purr" --component purr >> build/unreal-install.log
"$purr/bin/purr" --version
if [[ $native == yes ]]; then ctest --preset release -j 2 --no-tests=error -R '^purr_unreal_(lower|bridge|rooms)$'; fi
if [[ -n $engine ]]; then
    # The editor's Slate widgets still need a display even with rendering disabled.
    xvfb-run -a ctest --preset release --no-tests=error -R "^purr_unreal_($tests)\$"
fi
