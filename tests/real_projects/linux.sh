#!/usr/bin/env bash
# The whole of real_projects on a fresh Linux machine with clang, CMake, Ninja, Node.js and .NET 8: builds what each front end
# needs, gets its engine, and runs it.
#
#   bash tests/real_projects/linux.sh [-o <results>] <front end>... [-- <more words for run.mjs>]
#
# The results (<front end>.md, .json, and baseline.json as run.mjs --write would have it) go to <results>, $PWD/build/real-projects/out
# by default. Exit code: the worst of run.mjs's: 0 no worse than the baseline, 1 worse, 2 not measured.
# Any CPU does, but for Unity's, whose C# compiler is for x86-64. A machine for each front end is quickest: with 8 CPUs, 4 to 15
# minutes each.
set -euo pipefail
cd "$(dirname "$0")/../.."
repo=$PWD at=$PWD/build/real-projects out=$PWD/build/real-projects/out fronts=()
while [ $# -gt 0 ]; do
  case $1 in
    -o) out=$2; shift 2 ;;
    --) shift; break ;;
    *) fronts+=("$1"); shift ;;
  esac
done
[ ${#fronts[@]} -gt 0 ] || fronts=(unity godot godot-csharp unreal web)
has() { [[ " ${fronts[*]} " == *" $1 "* ]]; }
mkdir -p "$at/engines" "$out"
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
if command -v ccache > /dev/null; then export CMAKE_C_COMPILER_LAUNCHER=ccache CMAKE_CXX_COMPILER_LAUNCHER=ccache CCACHE_DIR=$PWD/build/ccache CCACHE_MAXSIZE=500M CCACHE_COMPILERCHECK=content; fi
cpu=$(uname -m) GODOT=4.7.2 UNITY=6000.3.29f1 UNITY_BUILD=96d2fe17529c
if has unity && [ "$cpu" != x86_64 ]; then echo "real projects: Unity's C# compiler runs on x86-64 alone, and this machine is $cpu" >&2; exit 2; fi
get() { curl -fsSL --retry 6 --retry-all-errors --retry-max-time 240 "$@"; }

tools() {
  local targets=(purr_cli purrls purr_platform)
  if has godot || has godot-csharp; then targets+=(purr_godot_addon); fi
  cmake --preset release && cmake --build --preset release --target "${targets[@]}" && cmake --install build/release --prefix "$at/purr" --component purr
}
csharp() {
  has unity && { dotnet build -c Release --nologo -v q compiler/csharp/PortTool; dotnet build -c Release --nologo -v q compiler/csharp/Analyzer; }
  has godot-csharp && dotnet build -c Release --nologo -v q compiler/csharp/Cli
  return 0
}
engines() {
  if has godot && [ ! -e "$at/engines/godot" ]; then
    local name=Godot_v$GODOT-stable_linux.$([ "$cpu" = aarch64 ] && echo arm64 || echo x86_64)
    get "https://github.com/godotengine/godot/releases/download/$GODOT-stable/$name.zip" -o "$at/engines/godot.zip"
    python3 -I -m zipfile -e "$at/engines/godot.zip" "$at/engines/godot.d" && chmod +x "$at/engines/godot.d/$name" && ln -s "$at/engines/godot.d/$name" "$at/engines/godot"
    command -v fc-list > /dev/null || { apt-get -o DPkg::Lock::Timeout=300 update -qq && apt-get -o DPkg::Lock::Timeout=300 install -y -qq --no-install-recommends libfontconfig1; }
  fi
  # Of Unity's editor, what the C# is compiled with: its DLLs, its compiler and its own packages. The editor itself isn't run
  if has unity && [ ! -e "$at/engines/unity/$UNITY/done" ]; then
    mkdir -p "$at/engines/unity/$UNITY"
    get "https://download.unity3d.com/download_unity/$UNITY_BUILD/LinuxEditorInstaller/Unity-$UNITY.tar.xz" | tar -xJ -C "$at/engines/unity/$UNITY" --wildcards \
      'Editor/Data/Managed/UnityEngine/*' 'Editor/Data/NetStandard/*' 'Editor/Data/DotNetSdkRoslyn/*' 'Editor/Data/Resources/PackageManager/BuiltInPackages/*'
    touch "$at/engines/unity/$UNITY/done"
  fi
}
web() {
  has web || return 0
  (cd web && npm ci --no-audit --no-fund --loglevel=error && npm run build)
}

began=$SECONDS jobs=()
for part in tools csharp engines web; do
  "$part" > "$out/$part.log" 2>&1 &
  jobs+=("$!:$part")
done
for job in "${jobs[@]}"; do
  wait "${job%%:*}" || { echo "real projects: ${job#*:} failed:"; tail -40 "$out/${job#*:}.log"; exit 2; }
done
echo "Built in $((SECONDS - began)) s"

worst=0
for front in "${fronts[@]}"; do
  words=(--frontend "$front" --purr "$at/purr/bin/purr" --work "$at/work")
  case $front in
    godot) words+=(--godot "$at/engines/godot" --godot-addon build/release/godot/addons/purr) ;;
    godot-csharp) words+=(--godot-addon build/release/godot/addons/purr) ;;
    unity) words+=(--unity "$at/engines/unity/$UNITY/Editor/Data") ;;
  esac
  code=0
  node tests/real_projects/run.mjs "${words[@]}" "$@" 2>&1 | tee "$out/$front.log" || code=$?
  [ "$code" -le "$worst" ] || worst=$code
  cp "$at/work/$front".{md,json} "$out/" 2> /dev/null || true
done
cp tests/real_projects/baseline.json "$out/" 2> /dev/null || true
exit "$worst"
