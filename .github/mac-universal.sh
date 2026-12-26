#!/bin/sh
# Gives what the package build made for Apple silicon its Intel half: each file named, by its path in a build tree, is
# made universal in build/package from the same one in build/macos-x86_64. One place, for a release and for Validate.
#   sh .github/mac-universal.sh platform/libpurr_platform.a godot/addons/purr/bin/purr_godot.macos.dylib
set -eu
for file in "$@"; do
    arm=build/package/$file
    intel=build/macos-x86_64/$file
    # Made universal before, it has an Intel half that may be an older build's
    if lipo "$arm" -verify_arch x86_64; then
        lipo "$arm" -thin arm64 -output "$arm.arm64"
    else
        cp "$arm" "$arm.arm64"
    fi
    lipo -create "$arm.arm64" "$intel" -output "$arm"
    rm "$arm.arm64"
    lipo "$arm" -verify_arch arm64 x86_64
    echo "$arm: $(lipo -archs "$arm")"
done
