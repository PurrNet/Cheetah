// Measures what it costs a game for every body to have what another object's `MovePosition` and `constraints` need:
// the package's Target, and in 3D its BodySettings, on each of
// a crowd of bodies whose code never uses them. Each case is the same game with other components on its bodies, run
// optimized by `purr run --profile`; the cases take turns, so what else the machine does falls on each alike, and each
// case's figure is its best run's mean. With --colliders, what it costs for another object's colliders to be told apart:
// a body's second collider an entity of its own instead of a shape on
// the body's, and in 2D a filter and what an offset is kept in on each. With --platforms, what one-way platforms cost, and
// those that let a body through as one (OneWay.group, Unity's Use One Way Grouping), a crate awake on each. With --joints,
// what a joint's spring costs as a drive (Box3D.JointDrive, which every engine's springs are), against the joint's own
// spring by a frequency: a bar hinged, a box on a slider and a bar on a ball joint, each to a still body, none asleep.
//
// Usage:
//   node tools/bench_body_extras.mjs [--purr <purr.exe>] [--bodies 2000] [--rounds 5] [--frames 900] [--work <dir>] [--asleep] [--colliders | --platforms | --joints]
//     --purr     the purr to run (default: build/dist/purr/bin/purr(.exe), which has the engine's files)
//     --asleep   the bodies rest, asleep; without it each drifts, awake, touching nothing
//     --work     where the games are written and built (default: build/bench-body-extras)
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const repo = dirname(dirname(fileURLToPath(import.meta.url)));
const args = process.argv.slice(2);
const opt = (name, fallback) => {
    const at = args.indexOf(name);
    return at >= 0 && at + 1 < args.length ? args[at + 1] : fallback;
};
const exe = process.platform === "win32" ? ".exe" : "";
const purr = resolve(opt("--purr", join(repo, "build", "dist", "purr", "bin", `purr${exe}`)));
const bodies = Number(opt("--bodies", "2000"));
const rounds = Number(opt("--rounds", "5"));
const frames = Number(opt("--frames", "900"));
const asleep = args.includes("--asleep"), colliders = args.includes("--colliders");
const platforms = args.includes("--platforms"), joints = args.includes("--joints");
const work = resolve(opt("--work", join(repo, "build", "bench-body-extras")));
if (!existsSync(purr)) {
    console.error(`bench_body_extras: there's no purr at ${purr}. Stage one (cmake --install) or pass --purr`);
    process.exit(2);
}
if (!(bodies > 0 && rounds > 0 && frames > 200)) {
    console.error("bench_body_extras: --bodies and --rounds must be over 0, and --frames over 200");
    process.exit(2);
}

const three = extra => `using Box3D;
scene Main { }
event(EarlySpawned) Setup(with Main)
{
    for (int i = 0; i < ${bodies}; i++)
        Spawn(Body { position = float3((i % 50) * 4, (i / 2500) * 4, ((i / 50) % 50) * 4), gravityScale = 0${asleep ? ", asleep = true" : ", velocity = float3(0.2, 0, 0)"} }, Sphere, CollisionFilter${extra});
}
`;
const two = extra => `using Box2D;
scene Main { }
event(EarlySpawned) Setup(with Main)
{
    for (int i = 0; i < ${bodies}; i++)
        Spawn(Body { position = float2((i % 50) * 4, (i / 50) * 4), gravityScale = 0${asleep ? ", asleep = true" : ", velocity = float2(0.2, 0)"} }, Circle, CollisionFilter${extra});
}
`;
// A body's Box and Sphere (2D: Circle), on one entity or the second a part
const place = (n, i) => n === 3 ? `position = float3((${i} % 50) * 4, 0, (${i} / 50) * 4), gravityScale = 0${asleep ? ", asleep = true" : ", velocity = float3(0.2, 0, 0)"}`
                                : `position = float2((${i} % 50) * 4, (${i} / 50) * 4), gravityScale = 0${asleep ? ", asleep = true" : ", velocity = float2(0.2, 0)"}`;
const pair = (n, apart, extra) => `using Box${n}D;
scene Main { }
component Kept { float2 offset; float2 x = float2(1, 0); float2 y = float2(0, 1); }
event(EarlySpawned) Setup(with Main)
{
    for (int i = 0; i < ${bodies}; i++)
    {
        var body = Spawn(Body { ${place(n, "i")} }, Box${apart ? "" : `, ${n === 3 ? "Sphere" : "Circle"}`}${extra});
        ${apart ? `Spawn(Part { of = body }, ${n === 3 ? "Sphere" : "Circle"}${extra});` : ""}
    }
}
`;
// Platforms side by side, a crate of two boxes resting on each, none asleep
const decks = extra => `using Box2D;
scene Main { }
component Deck { }
event(EarlySpawned) Setup(with Main)
{
    for (int i = 0; i < ${bodies}; i++)
    {
        float2 at = float2((i % 50) * 4, (i / 50) * 4);
        Spawn(Body { type = BodyType.Static, position = at }, Box { size = float2(3, 0.4) }, Deck${extra});
        var crate = Spawn(Body { position = at + float2(0, 0.5), sleepSpeed = 0 }, Box { size = float2(0.5, 0.5) });
        Spawn(Part { of = crate }, Box { size = float2(0.5, 0.5), offset = float2(0.6, 0) });
    }
}
`;
// Bodies each joined to a still one of its own place, 100 newton meters a radian (or newtons a meter) and a damper of 5
const sprung = (joint, spring, axis) => `using Box3D;
scene Main { }
event(EarlySpawned) Setup(with Main, mut Physics physics)
{
    physics.sleeping = false;
    var hold = Spawn(Body { type = BodyType.Static });
    for (int i = 0; i < ${bodies}; i++)
    {
        float3 at = float3((i % 50) * 4, (i / 2500) * 4, ((i / 50) % 50) * 4);
        var bar = Spawn(Body { position = at + float3(1, 0, 0) }, Box { size = float3(2, 0.2, 0.2), density = 12.5 }, CollisionFilter);
        Spawn(Joint { a = hold, b = bar, anchorA = at, anchorB = float3(-1, 0, 0), rotationA = ${axis}, rotationB = ${axis} }, ${joint}${spring});
    }
}
`;
const level = "quaternion(0, 0, 0, 1)", up = "quaternion(0, 0, 0.70710678, 0.70710678)";
const cases = joints ? [
    { name: "a hinge, no spring", pack: "box3d", text: sprung("RevoluteJoint", "", level) },
    { name: "a hinge, its own spring, nothing more", pack: "box3d", text: sprung("RevoluteJoint", " { enableSpring = true, hertz = 2.742964, dampingRatio = 0.4308637 }", level) },
    { name: "a hinge, a drive", pack: "box3d", text: sprung("RevoluteJoint", ", JointDrive { stiffness = 100, damping = 5 }", level) },
    { name: "a slider, its own spring, nothing more", pack: "box3d", text: sprung("PrismaticJoint", " { enableSpring = true, hertz = 1.5915494, dampingRatio = 0.25 }", up) },
    { name: "a slider, a drive", pack: "box3d", text: sprung("PrismaticJoint", ", JointDrive { stiffness = 100, damping = 5 }", up) },
    { name: "a ball, its own spring, nothing more", pack: "box3d", text: sprung("SphericalJoint", " { enableSpring = true, hertz = 3.342922, dampingRatio = 0.525105 }", level) },
    { name: "a ball, a drive", pack: "box3d", text: sprung("SphericalJoint", ", JointDrive { stiffness = 100, damping = 5, twistStiffness = 100, twistDamping = 5 }", level) },
] : platforms ? [
    { name: "2D, solid platforms, nothing more", pack: "box2d", text: decks("") },
    { name: "2D, one-way", pack: "box2d", text: decks(", OneWay") },
    { name: "2D, one-way, each grouping", pack: "box2d", text: decks(", OneWay { group = 1 }") },
] : colliders ? [
    { name: "3D, two colliders on the body's entity, nothing more", pack: "box3d", text: pair(3, false, ", CollisionFilter") },
    { name: "3D, the second apart", pack: "box3d", text: pair(3, true, ", CollisionFilter") },
    { name: "2D, two colliders on the body's entity, nothing more", pack: "box2d", text: pair(2, false, "") },
    { name: "2D, a filter", pack: "box2d", text: pair(2, false, ", CollisionFilter") },
    { name: "2D, the second apart, a filter each", pack: "box2d", text: pair(2, true, ", CollisionFilter") },
    { name: "2D, ...and an offset's keep each", pack: "box2d", text: pair(2, true, ", CollisionFilter, Kept") },
] : [
    { name: "3D, nothing more", pack: "box3d", text: three("") },
    { name: "3D, a Target each", pack: "box3d", text: three(", Target") },
    { name: "3D, a BodySettings each", pack: "box3d", text: three(", BodySettings") },
    { name: "3D, both", pack: "box3d", text: three(", Target, BodySettings") },
    { name: "2D, nothing more", pack: "box2d", text: two("") },
    { name: "2D, a Target each", pack: "box2d", text: two(", Target") },
];
for (const [i, c] of cases.entries()) {
    c.dir = join(work, joints ? `j${i}` : platforms ? `p${i}` : colliders ? `c${i}` : String(i));
    c.runs = [];
    mkdirSync(c.dir, { recursive: true });
    writeFileSync(join(c.dir, "main.purr"), c.text);
    writeFileSync(join(c.dir, "purr.packages"), `"${join(repo, "packages", c.pack).replaceAll("\\", "/")}"\n`);
}
for (let round = 0; round < rounds; round++) {
    for (const c of cases) {
        const profile = join(c.dir, "profile.json");
        const run = spawnSync(purr, ["run", "--release", "--frames", String(frames), "--profile-warmup", "120", "--profile", profile],
            { cwd: c.dir, encoding: "utf8", env: { ...process.env, PURR_HIDDEN: "1" } });
        if (run.status !== 0) {
            console.error(`bench_body_extras: ${c.name} didn't run (exit ${run.status})\n${run.stdout}${run.stderr}`);
            process.exit(1);
        }
        c.runs.push(JSON.parse(readFileSync(profile, "utf8")));
    }
}
const best = c => c.runs.reduce((a, b) => (a.cpu_work.mean_ms <= b.cpu_work.mean_ms ? a : b));
console.log(`${bodies} bodies, ${joints ? "each on a joint" : platforms ? "awake on platforms" : asleep ? "asleep" : "awake and drifting"}, best of ${rounds} runs of ${frames - 120} ticks, ${cases[0].runs[0].metadata.threads} threads`);
let base = 0, least = 0;
for (const c of cases) {
    const p = best(c), us = p.cpu_work.mean_ms * 1000;
    const fastest = Math.min(...c.runs.map(r => r.cpu_work.min_ms * 1000)); // What a busy machine disturbs least
    if (c.name.endsWith("nothing more")) { base = us; least = fastest; }
    const means = c.runs.map(r => (r.cpu_work.mean_ms * 1000).toFixed(0)).join(" ");
    console.log(`${us.toFixed(1).padStart(8)} us a tick  ${(us - base >= 0 ? "+" : "") + (us - base).toFixed(1).padStart(6)}  ${c.name}  (fastest tick ${fastest.toFixed(0)}, ${fastest - least >= 0 ? "+" : ""}${(fastest - least).toFixed(0)}; every run: ${means})`);
    for (const s of p.systems)
        if (/Target|BodySettings|ConfigureBodies|OneWay|Joint|Step/.test(s.source.name)) console.log(`${(s.mean_frame_ms * 1000).toFixed(2).padStart(16)} us  ${s.source.name}`);
}
