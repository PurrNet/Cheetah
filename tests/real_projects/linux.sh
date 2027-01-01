#!/usr/bin/env bash
# The whole of real_projects on a fresh Linux machine with clang, CMake, Ninja, Node.js and .NET 8: builds what each front end
# needs, gets its engine, and runs it.
#
#   bash tests/real_projects/linux.sh [-o <results>] <front end>... [-- <more words for run.mjs>]
#
# The results (<front end>.md, .json, and baseline.json as run.mjs --write would have it) go to <results>, $PWD/build/real-projects/out
# by default. Exit code: the worst of run.mjs's: 0 no worse than the baseline, 1 worse, 2 not measured. A site that doesn't answer
# is no failure: the front ends that need what it has are left out, which the last line says, or the one project is.
# Any CPU does, but for Unity's, whose C# compiler is for x86-64. A machine for each front end is quickest: with 8 CPUs, 2 to 8
# minutes each, and Unity's 20.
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
[ ${#fronts[@]} -gt 0 ] || fronts=(unity godot godot-csharp unreal web web-marked)
has() { [[ " ${fronts[*]} " == *" $1 "* ]]; }
mkdir -p "$at/engines" "$out"
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
if command -v ccache > /dev/null; then export CMAKE_C_COMPILER_LAUNCHER=ccache CMAKE_CXX_COMPILER_LAUNCHER=ccache CCACHE_DIR=$PWD/build/ccache CCACHE_MAXSIZE=500M CCACHE_COMPILERCHECK=content; fi
cpu=$(uname -m) GODOT=4.7.2 UNITY=6000.3.29f1 UNITY_BUILD=96d2fe17529c
if has unity && [ "$cpu" != x86_64 ]; then echo "real projects: Unity's C# compiler runs on x86-64 alone, and this machine is $cpu" >&2; exit 2; fi
# A part that ends with AWAY couldn't get something, and one that fails otherwise is broken
AWAY=3
get() {
  local code=0
  curl -fsSL --retry "${RETRIES:-6}" --retry-all-errors --retry-max-time 240 "$@" || code=$?
  [ $code != 0 ] || return 0
  [ $code != 23 ] || return 1 # It couldn't be written
  [ "$(curl -sIL --max-time 60 -o /dev/null -w '%{http_code}' "$1")" != 404 ] || return 1 # The address is wrong
  return $AWAY
}
# Runs what follows the address, which gets things of that site: it's broken only if it fails each time while the site answers
from() {
  local site=$1 tries
  shift
  for tries in 1 2 3; do
    "$@" && return 0
    curl -fsSL --max-time 30 -o /dev/null "$site" || return $AWAY
    sleep $((tries * 5))
  done
  return 1
}

tools() {
  local targets=(purr_cli purrls purr_platform)
  if has godot || has godot-csharp; then targets+=(purr_godot_addon); fi
  cmake --preset release && cmake --build --preset release --target "${targets[@]}" && cmake --install build/release --prefix "$at/purr" --component purr
}
csharp() {
  local tools=() tool
  if has unity; then tools+=(PortTool Analyzer); fi
  if has godot-csharp; then tools+=(Cli); fi
  for tool in "${tools[@]}"; do
    from https://api.nuget.org/v3/index.json dotnet restore -v q "compiler/csharp/$tool" || exit $?
    dotnet build --no-restore -c Release --nologo -v q "compiler/csharp/$tool" || exit 1
  done
}
godot_engine() {
  if has godot && [ ! -e "$at/engines/godot" ]; then
    local name=Godot_v$GODOT-stable_linux.$([ "$cpu" = aarch64 ] && echo arm64 || echo x86_64)
    get "https://github.com/godotengine/godot/releases/download/$GODOT-stable/$name.zip" -o "$at/engines/godot.zip" || exit $?
    python3 -I -m zipfile -e "$at/engines/godot.zip" "$at/engines/godot.d" && chmod +x "$at/engines/godot.d/$name" && ln -s "$at/engines/godot.d/$name" "$at/engines/godot"
    command -v fc-list > /dev/null || { apt-get -o DPkg::Lock::Timeout=300 update -qq && apt-get -o DPkg::Lock::Timeout=300 install -y -qq --no-install-recommends libfontconfig1; } || exit $AWAY
  fi
}
unity_editor() {
  # Of Unity's editor, what the C# is compiled with: its DLLs, its compiler and its own packages. The editor itself isn't run
  if has unity && [ ! -e "$at/engines/unity/$UNITY/done" ]; then
    local tries got
    for tries in 1 2 3; do
      rm -rf "$at/engines/unity/$UNITY" && mkdir -p "$at/engines/unity/$UNITY"
      # (Tried again as a whole: curl's own retry would put a second start into the pipe)
      RETRIES=0 get "https://download.unity3d.com/download_unity/$UNITY_BUILD/LinuxEditorInstaller/Unity-$UNITY.tar.xz" | tar -xJ -C "$at/engines/unity/$UNITY" --wildcards \
        'Editor/Data/Managed/UnityEngine/*' 'Editor/Data/NetStandard/*' 'Editor/Data/DotNetSdkRoslyn/*' 'Editor/Data/Resources/PackageManager/BuiltInPackages/*' &&
        touch "$at/engines/unity/$UNITY/done" && return 0
      got=${PIPESTATUS[0]}
      [ "$got" = $AWAY ] || exit 1
      sleep $((tries * 5))
    done
    exit $AWAY
  fi
}
web_packages() {
  has web || has web-marked || return 0
  cd web
  from https://registry.npmjs.org/typescript npm ci --no-audit --no-fund --loglevel=error || exit $?
  npm run build || exit 1
}
# What each front end is run with
declare -A needs=([unity]="csharp unity_editor" [godot]=godot_engine [godot-csharp]=csharp [web]=web_packages [web-marked]=web_packages [unreal]=)

began=$SECONDS jobs=() away=()
for part in tools csharp godot_engine unity_editor web_packages; do
  "$part" > "$out/$part.log" 2>&1 &
  jobs+=("$!:$part")
done
for job in "${jobs[@]}"; do
  code=0 part=${job#*:}
  wait "${job%%:*}" || code=$?
  [ $code = 0 ] || { echo "real projects: $part $([ $code = $AWAY ] && echo "couldn't be had, as a site didn't answer" || echo failed):"; tail -40 "$out/$part.log"; }
  case $code in 0) ;; $AWAY) away+=("$part") ;; *) exit 2 ;; esac
done
echo "Built in $((SECONDS - began)) s"

worst=0 left=()
for front in "${fronts[@]}"; do
  for part in ${needs[$front]}; do
    if [[ " ${away[*]} " == *" $part "* ]]; then left+=("$front"); continue 2; fi
  done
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
[ ${#left[@]} = 0 ] || echo "NOT MEASURED, and no failure, as a site didn't answer: ${left[*]}"
exit "$worst"
