#!/usr/bin/env bash
# Shared by the Unity and Unreal development images. Build purr against the editor's own system libraries.
install_editor_tools() {
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends sudo git curl ca-certificates gnupg lsb-release "$@" > /dev/null
    local version major codename
    version=$(sed -nE 's/^set\(PURR_LLVM_VERSION ([0-9.]+)\).*/\1/p' cmake/LLVM.cmake)
    major=${version%%.*}
    codename=$(lsb_release -cs)
    RUNNER_TEMP=${RUNNER_TEMP:-/tmp} bash .github/llvm-key.sh
    echo "deb https://apt.llvm.org/$codename/ llvm-toolchain-$codename-$major main" > /etc/apt/sources.list.d/llvm.list
    apt-get update -qq
    apt-get install -y -qq --no-install-recommends "clang-$major" "lld-$major" "llvm-$major" > /dev/null
    export LLVM_ROOT="/usr/lib/llvm-$major"
    export PATH="$LLVM_ROOT/bin:$PATH"
}
