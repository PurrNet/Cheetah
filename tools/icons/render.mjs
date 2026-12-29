// Writes each engine's icons from the SVGs beside this file. Run after one changes, and commit what it wrote:
//
//     node tools/icons/render.mjs [--check]
//
// Unity takes a PNG of 128 pixels square on nothing (its editor reads no SVG): every icon in `unity`, named as the
// component or window. Godot and Unreal draw the SVG itself, at the size their editor shows it: `godot` and `unreal`
// name each class and the picture it has, the same as Unity's where the thing is the same. Unreal's plugin has a PNG of
// its own in the Plugins window. Headless Chrome or Edge draws the PNGs (PURR_BROWSER names another); nothing opens a
// window. --check draws nothing, and fails where a Godot or Unreal copy isn't its SVG's.
//
// A new icon in Unity also needs its PNG's `.meta` (copy another's, with a GUID of its own) and that GUID in the
// script's `.cs.meta`; in Godot, `@icon` in the script and `[Icon]` on the C# class; in Unreal nothing more.
// Only plain shapes, strokes and transforms: Unreal's SVG reader has no clip paths, masks or `<use>`.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const root = resolve(here, '../..');
const size = 128;

const unity = ['CheetahStatistics', 'PlayerSpawner', 'PurrAnimator', 'PurrCharacterController', 'PurrCharacterJoint', 'PurrChunkViewer',
    'PurrConfigurableJoint', 'PurrDistanceJoint2D', 'PurrEntity', 'PurrFixedJoint', 'PurrFixedJoint2D', 'PurrFrictionJoint2D',
    'PurrHingeJoint', 'PurrHingeJoint2D', 'PurrMatchTransport', 'PurrMeshCollider', 'PurrNavMeshAgent', 'PurrPortWindow', 'PurrProfilerWindow',
    'PurrRigidbody', 'PurrRigidbody2D', 'PurrRunner', 'PurrScheduleWindow', 'PurrServerBuildWindow', 'PurrSliderJoint2D',
    'PurrSpringJoint', 'PurrSpringJoint2D', 'PurrTimeTravelWindow', 'PurrWheelCollider', 'PurrWheelJoint2D', 'UnityOnlyPhysics'];
const godot = {
    PurrAnimator: 'PurrAnimator',
    PurrChunkViewer: 'PurrChunkViewer',
    PurrJoint3D: 'PurrJoint3D',
    PurrMeshCollider: 'PurrMeshCollider',
    PurrNavigationAgent3D: 'PurrNavMeshAgent',
    PurrPlayerSpawner2D: 'PlayerSpawner',
    PurrPlayerSpawner3D: 'PlayerSpawner',
    PurrRunner: 'PurrRunner',
    SimulatedAnimatableBody2D: 'SimulatedAnimatableBody2D',
    SimulatedAnimatableBody3D: 'SimulatedAnimatableBody3D',
    SimulatedArea2D: 'SimulatedArea2D',
    SimulatedArea3D: 'SimulatedArea3D',
    SimulatedCharacterBody2D: 'SimulatedCharacterBody2D',
    SimulatedCharacterBody3D: 'PurrCharacterController',
    SimulatedComponent: 'SimulatedComponent',
    SimulatedEvents: 'SimulatedEvents',
    SimulatedIdentity: 'PurrEntity',
    SimulatedIdentity2D: 'SimulatedIdentity2D',
    SimulatedRigidBody2D: 'PurrRigidbody2D',
    SimulatedRigidBody3D: 'PurrRigidbody',
    SimulatedStaticBody2D: 'SimulatedStaticBody2D',
    SimulatedStaticBody3D: 'SimulatedStaticBody3D',
    SimulatedVehicleBody3D: 'SimulatedVehicleBody3D',
};
// By the class's name as Unreal has it, with no U or A, and the editor's windows
const unreal = {
    CheetahStatisticsComponent: 'CheetahStatistics',
    MatchAuthenticator: 'MatchAuthenticator',
    PurrAnimatorComponent: 'PurrAnimator',
    PurrBodyComponent: 'PurrRigidbody',
    PurrCarComponent: 'PurrWheelCollider',
    PurrCharacterMovement: 'PurrCharacterController',
    PurrChunkViewerComponent: 'PurrChunkViewer',
    PurrMatchWindow: 'CheetahStatistics',
    PurrPathFollowing: 'PurrNavMeshAgent',
    PurrPlayerSpawner: 'PlayerSpawner',
    PurrProfilerWindow: 'PurrProfilerWindow',
    PurrScheduleWindow: 'PurrScheduleWindow',
    PurrServerBuildWindow: 'PurrServerBuildWindow',
    PurrTimeTravelWindow: 'PurrTimeTravelWindow',
    PurrWheelComponent: 'PurrWheelCollider',
    SimulatedActor: 'PurrEntity',
    SimulatedComponent: 'SimulatedComponent',
};

const pngs = [...unity.map((name) => [name, `unity/dev.purrnet.cheetah/Editor/Icons/${name}.png`]), ['CheetahPlugin', 'unreal/Purr/Resources/Icon128.png']];
const svg = (name) => readFileSync(join(here, `${name}.svg`), 'utf8').replaceAll('\r\n', '\n');
// 16 pixels, what both editors show an icon at, and scaled from the vectors on a denser screen
const small = (name) => svg(name).replace('viewBox=', 'width="16" height="16" viewBox=');
const copies = [
    ...Object.entries(godot).map(([name, from]) => [`godot/addons/purr/icons/${name}.svg`, small(from)]),
    // Godot imports a picture as it finds it: this has it drawn again for an editor scaled up
    ...Object.keys(godot).map((name) => [`godot/addons/purr/icons/${name}.svg.import`,
        '[remap]\n\nimporter="texture"\ntype="CompressedTexture2D"\n\n[params]\n\neditor/scale_with_editor_scale=true\n']),
    ...Object.entries(unreal).map(([name, from]) => [`unreal/Purr/Resources/Icons/${name}.svg`, small(from)]),
];

const used = new Set([...pngs.map(([name]) => name), ...Object.values(godot), ...Object.values(unreal)]);
const unused = readdirSync(here).filter((name) => name.endsWith('.svg') && !used.has(name.slice(0, -'.svg'.length)));
if (unused.length) {
    console.error(`No engine takes ${unused.join(', ')}: name it in unity, godot or unreal in tools/icons/render.mjs, or delete it`);
    process.exit(1);
}
if (process.argv.includes('--check')) {
    const old = copies.filter(([to, text]) => !existsSync(join(root, to)) || readFileSync(join(root, to), 'utf8').replaceAll('\r\n', '\n') !== text)
        .map(([to]) => to).concat(pngs.map(([, to]) => to).filter((to) => !existsSync(join(root, to))));
    if (old.length) {
        console.error(`Not what tools/icons has: ${old.join(', ')}. Run node tools/icons/render.mjs and commit what it writes`);
        process.exit(1);
    }
    console.log(`${copies.length + pngs.length} icon files are there, and the SVGs are tools/icons' own`);
    process.exit(0);
}

const browser = process.env.PURR_BROWSER || [
    'C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
    'C:/Program Files/Microsoft/Edge/Application/msedge.exe',
    'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
    '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
    '/usr/bin/google-chrome',
    '/usr/bin/chromium',
].find((path) => existsSync(path));
if (!browser || !existsSync(browser)) {
    console.error('No Chrome or Edge found to draw the icons with: set PURR_BROWSER to one');
    process.exit(1);
}
for (const [to, text] of copies) {
    mkdirSync(dirname(join(root, to)), { recursive: true });
    writeFileSync(join(root, to), text);
}
const scratch = mkdtempSync(join(tmpdir(), 'purr-icons-'));
try {
    for (const [name, to] of pngs) {
        const page = join(scratch, `${name}.html`);
        const png = join(root, to);
        mkdirSync(dirname(png), { recursive: true });
        writeFileSync(page, '<!doctype html><style>html,body{margin:0;background:transparent}' +
                            `svg{display:block;width:${size}px;height:${size}px}</style>` + svg(name));
        rmSync(png, { force: true });
        const ran = spawnSync(browser, [
            '--headless=new', '--mute-audio', '--disable-gpu', '--hide-scrollbars', '--no-first-run',
            '--default-background-color=00000000', '--force-device-scale-factor=1',
            `--user-data-dir=${join(scratch, 'profile')}`, `--window-size=${size},${size}`,
            `--screenshot=${png}`, pathToFileURL(page).href,
        ], { stdio: 'ignore', timeout: 60000 });
        if (ran.status !== 0 || !existsSync(png)) {
            console.error(`${name}.svg was not drawn: ${browser} ended with ${ran.status ?? ran.error?.message}`);
            process.exit(1);
        }
    }
} finally {
    rmSync(scratch, { recursive: true, force: true });
}
console.log(`Drew ${pngs.length} PNGs, and wrote ${Object.keys(godot).length} SVGs for Godot and ${Object.keys(unreal).length} for Unreal`);
