#!/bin/sh
# A released purr on a player's system, with no compiler and no headers there: it builds games of every kind that
# system builds, and they run. release.yml runs it in the oldest Linux systems and on the oldest macOS there is.
#   sh .github/try-package.sh <the unpacked package> [<folder of games other systems' packages built for Linux>]
set -eu
purr=$1/bin/purr
work=$(mktemp -d)
export PURR_HIDDEN=1 PURR_EXTERNAL_DIRS=
mkdir "$work/game"
printf 'singleton Count { int n; }\nsystem Tick(mut Count c) { c.n += 1; }\nscene Main { }\n' > "$work/game/main.purr"
"$purr" --version | head -1
built() { # <what it is> <the program> <its arguments>...
    echo "$1"
    shift
    "$@" || { echo "::error::$1 ended with $?"; exit 1; }
}
for options in "" "--release" "--distribution" "--linux --distribution"; do
    # Intel Linux's game doesn't run on a Mac: built there, and run by the Linux systems
    "$purr" build "$work/game" $options -o "$work/out/game"
    case "$options $(uname -s)" in *--linux*Darwin) continue ;; esac
    built "a game built with '$options'" "$work/out/game" --frames 60
done
"$purr" build "$work/game" --server --release -o "$work/out/game-server"
built "a server" "$work/out/game-server" --anonymous --udp-only --port 27846 --frames 10
"$purr" build "$work/game" --distribution --web -o "$work/out/web/index.html"
if [ $# -gt 1 ]; then
    for game in "$2"/*/game; do
        chmod +x "$game"
        built "a game $(basename "$(dirname "$game")")" "$game" --frames 60
    done
fi
rm -rf "$work"
echo "the package builds and runs games here"
