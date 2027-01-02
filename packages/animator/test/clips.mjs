// Writes the test game's clips, as the Unity editor's export writes a clip's
// samples (PURRCLIP, animator_bridge.c), into clips/. Run it after a change to
// what's below: node packages/animator/test/clips.mjs
//
// Every clip has 4 samples a second, so its times are exact in binary.

import { mkdirSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const out = join(here, "clips");
mkdirSync(out, { recursive: true });

const I = [0, 0, 0, 1];
const ONE = [1, 1, 1];

// tracks: for each track, its poses, one a frame ([position, rotation?, scale?]); root: a pose a frame, or none
function clip(name, frames, tracks, root) {
    const floats = [];
    for (let f = 0; f < frames; f++)
        for (const track of tracks) {
            const [p, q = I, s = ONE] = track[Math.min(f, track.length - 1)];
            floats.push(...p, ...q, ...s);
        }
    if (root)
        for (let f = 0; f < frames; f++) floats.push(...root[f][0], ...(root[f][1] ?? I));
    const bytes = Buffer.alloc(24 + floats.length * 4);
    bytes.write("PURRCLIP", 0, "latin1");
    bytes.writeUInt32LE(1, 8);
    bytes.writeUInt32LE(tracks.length, 12);
    bytes.writeUInt32LE(frames, 16);
    bytes.writeUInt32LE(root ? 1 : 0, 20);
    floats.forEach((v, i) => bytes.writeFloatLE(v, 24 + i * 4));
    writeFileSync(join(out, name + ".clip"), bytes);
}

const yaw = degrees => [0, Math.sin((degrees * Math.PI) / 360), 0, Math.cos((degrees * Math.PI) / 360)];

const pitch = degrees => [yaw(degrees)[1], 0, 0, yaw(degrees)[3]];
const roll = degrees => [0, 0, yaw(degrees)[1], yaw(degrees)[3]];

// The hand, still
clip("Idle", 5, [[[[0, 1, 0]]]]);
// No bone moves; the root goes 1 forward a loop
clip("Walk", 5, [], [0, 0.25, 0.5, 0.75, 1].map(z => [[0, 0, z]]));
// The hand goes out 1 and back in half a second
clip("Jab", 3, [[[[0, 1, 0]], [[0, 1, 1]], [[0, 1, 0]]]]);
clip("Hit", 2, [[[[0, 1, -1]]]]);
clip("Rise", 3, [[[[0, 2, 0]]]]);
// The left hand up
clip("Wave", 2, [[[[-1, 2, 0]]]]);
clip("Block", 2, [[[[0, 1, 0.5]]]]);
// The hand from rest to half right: as an additive layer's, half right of what's under it
clip("Lean", 2, [[[[0, 1, 0]], [[0.5, 1, 0]]]]);
// A chain's three bones: a quarter left, a quarter up and level, the last a step along the second
clip("Bent", 2, [[[[0, 0, 0], yaw(90)]], [[[0, 1, 0], pitch(90)]], [[[0, 1, 0]]]]);
// ...all of them level, the last two steps along
clip("Level", 2, [[[[0, 0, 0]]], [[[0, 1, 0]]], [[[0, 2, 0]]]]);
// How far the second goes, as an additive sequence of Unreal's: half a step right, a quarter's roll, twice as wide
clip("Twist", 2, [[[[0.5, 0, 0], roll(90), [1, 0, 0]]]]);
// The root goes 1 right as it turns a quarter, left
clip("Turn", 5, [], [0, 1, 2, 3, 4].map(k => [[k / 4, 0, 0], yaw(k * 22.5)]));
// ...and rolls a quarter instead, in the plane (bodies.purr)
clip("Wheel", 5, [], [0, 1, 2, 3, 4].map(k => [[k / 4, 0, 0], roll(k * 22.5)]));
// The hand up and out, turned a quarter and twice its size
clip("Reach", 2, [[[[0, 1, 1], yaw(90), [2, 2, 2]]]]);
// A rig of 60 bones in a chain, each moving and turning every frame, 60 samples a second: what a fighter's clips cost
// a pose (game_test.c's animator_pose_cost)
const swing = Array.from({ length: 60 }, (_, b) => Array.from({ length: 61 }, (_, f) => [[b * 0.01, f * 0.01, 0], yaw(f + b)]));
clip("Swing", 61, swing);
clip("Sway", 61, swing.map(track => track.map(([p, q]) => [[p[0], -p[1], 0], q])));
// No bone moves; the root goes 1 forward in its first half and 3 in its second (plays.purr)
clip("Faster", 5, [], [0, 0.5, 1, 2.5, 4].map(z => [[0, 0, z]]));
// Two bones, 16 right in a second: at 16 ticks a second one a tick (between.purr). ...and the same up, from 100
clip("Right", 5, [0, 1].map(() => [0, 1, 2, 3, 4].map(k => [[k * 4, 0, 0]])));
clip("Up", 5, [0, 1].map(() => [0, 1, 2, 3, 4].map(k => [[0, 100 + k * 4, 0]])));
