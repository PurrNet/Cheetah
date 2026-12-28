#!/bin/sh
# A released purr on a player's system, with no compiler and no headers there: it builds games of every kind that
# system builds, and they run. release.yml runs it in the oldest Linux systems, a new one, and on the oldest macOS
# there is.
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
# Rooms, and what's fetched, go by the system's own OpenSSL (platform/src/rtc/tls.c): one newer than purr knows shows
# here, as Fedora 45's 4 would have. Nobody is at this relay: the server looks for OpenSSL before it finds that out
for library in /usr/lib64/libssl.so.[0-9]* /usr/lib/*/libssl.so.[0-9]*; do
    [ -e "$library" ] || continue
    PURR_RELAY=wss://127.0.0.1:1 timeout 60 "$work/out/game-server" --anonymous --port 27846 --frames 10 > "$work/room.txt" 2>&1 \
        || { cat "$work/room.txt"; echo "::error::a server with a room ended with an error"; exit 1; }
    if grep "need OpenSSL" "$work/room.txt"; then echo "::error::purr can't use this system's OpenSSL, $library"; exit 1; fi
    grep "lost the relay" "$work/room.txt" || { cat "$work/room.txt"; echo "::error::the server opened no room"; exit 1; }
    echo "a server's room uses this system's OpenSSL, $library"
    break
done
"$purr" build "$work/game" --distribution --web -o "$work/out/web/index.html"
if [ $# -gt 1 ]; then
    for game in "$2"/*/game; do
        chmod +x "$game"
        built "a game $(basename "$(dirname "$game")")" "$game" --frames 60
    done
fi
rm -rf "$work"
echo "the package builds and runs games here"
