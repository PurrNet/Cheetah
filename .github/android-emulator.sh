#!/usr/bin/env bash
# Boots an Android emulator (emulator-5554) on GitHub's Linux machine, which runs one with KVM, and returns once it has
# started: for the tests that pin a simulation's bits there, and for the game Godot exports.
#   bash .github/android-emulator.sh
set -eo pipefail
# Keep the SDK. Leave room for its system image, the fresh AVD and the native build.
sudo rm -rf /opt/ghc /usr/local/.ghcup /opt/hostedtoolcache/CodeQL /usr/local/share/boost
echo 'KERNEL=="kvm", GROUP="kvm", MODE="0666", OPTIONS+="static_node=kvm"' | sudo tee /etc/udev/rules.d/99-kvm4all.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --name-match=kvm
image='system-images;android-34;google_apis;x86_64'
tools="$ANDROID_HOME/cmdline-tools/latest/bin"
{ yes 2>/dev/null || :; } | "$tools/sdkmanager" --install emulator platform-tools "$image" > /dev/null
# Current command-line tools and the emulator can use different default AVD directories.
export ANDROID_AVD_HOME="$RUNNER_TEMP/avd"
mkdir -p "$ANDROID_AVD_HOME"
echo no | "$tools/avdmanager" create avd -n purr -k "$image"
"$ANDROID_HOME/emulator/emulator" -list-avds | grep -Fx purr
# Only a test's programs and their fixtures, or one game, are pushed to this device.
config="$ANDROID_AVD_HOME/purr.avd/config.ini"
sed -i '/^disk\.dataPartition\.size[[:space:]]*=/d' "$config"
echo 'disk.dataPartition.size=2048M' >> "$config"
adb="$ANDROID_HOME/platform-tools/adb"
"$adb" start-server
nohup "$ANDROID_HOME/emulator/emulator" -avd purr -no-window -no-audio -no-boot-anim -no-snapshot \
  -no-metrics -gpu swiftshader_indirect > emulator.log 2>&1 &
emulator_pid=$!
deadline=$((SECONDS + 600))
until [ "$(timeout 10 "$adb" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ]; do
  if ! kill -0 "$emulator_pid" 2>/dev/null || (( SECONDS >= deadline )); then
    tail -50 emulator.log
    exit 1
  fi
  sleep 2
done
