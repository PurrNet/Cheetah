// Measures character controllers: a floor of walkers, each moved along it and then by
// its fall every tick, as the mover test's (packages/box3d/test/mover.purr) and Unity's CharacterController.Move walk
// one. Runs an optimized `purr run --profile` and prints the tick's mean and the systems that cost the most, with
// Box3D's controller systems always among them.
//
// Usage:
//   node tools/bench_controllers.mjs [--purr <purr.exe>] [--walkers 1000] [--frames 1200] [--warmup 120] [--work <dir>]
//     --purr     the purr to run (default: build/dist/purr/bin/purr(.exe), which has the engine's files)
//     --walkers  how many walkers (default 1000), 6 m apart on a grid 32 wide
//     --steep    every walker pushes into ground at 60 degrees, over its slope limit (a step undone each tick)
//     --work     where the game is written and built (default: build/bench-controllers)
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
const walkers = Number(opt("--walkers", "1000"));
const frames = Number(opt("--frames", "1200"));
const warmup = Number(opt("--warmup", "120"));
const steep = args.includes("--steep");
const work = resolve(opt("--work", join(repo, "build", "bench-controllers")));
if (!existsSync(purr)) {
    console.error(`bench_controllers: there's no purr at ${purr}. Stage one (cmake --install) or pass --purr`);
    process.exit(2);
}
if (!(walkers > 0 && frames > warmup && warmup >= 0)) {
    console.error("bench_controllers: --walkers must be over 0, and --frames over --warmup");
    process.exit(2);
}

// The ground: a floor, or a floor and a slope of 60 degrees in front of every walker's row
const slopes = steep
    ? `for (int row = 0; row < ${Math.ceil(walkers / 32)}; row++)
        Spawn(Body { type = BodyType.Static, position = float3(100, 0, row * 6 - 96), rotation = quaternion.AxisAngle(float3(0, 0, 1), Math.Radians(60)) },
              Box { size = float3(8, 0.5, 6) });`
    : "";
const game = `using Box3D;

// ${walkers} walkers on one floor, each moved twice a tick (tools/bench_controllers.mjs)
scene Main { }

component Walker { float3 heading; float fall; }

event(EarlySpawned) Setup(with Main)
{
    Spawn(Body { type = BodyType.Static, position = float3(0, -0.5, 0) }, Box { size = float3(1000, 1, 1000) });
    ${slopes}
    for (int i = 0; i < ${walkers}; i++)
    {
        float x = ${steep ? "96.5" : "(i % 32) * 6 - 96"};
        float z = (i / 32) * 6 - 96 + ${steep ? "(i % 32) * 0.15f" : "0"};
        Spawn(Body { type = BodyType.Kinematic, position = float3(x, 0.08, z) }, Capsule { offset = float3(0, 1, 0) },
              CharacterController, Target, Walker { heading = float3(1, 0, 0) });
    }
}

[Before(PhysicsStages.Step)]
system Walk(Physics physics, Time time, mut Walker walker, mut CharacterController controller, Capsule capsule, Body body, mut Target target)
{
    if ((controller.collisionFlags & 4) != 0 && walker.fall < 0) walker.fall = -2;
    mut float3 at = physics.Move(controller, capsule, body.position, walker.heading * 2 * time.dt, time.dt);
    at = physics.Move(controller, capsule, at, float3(0, walker.fall * time.dt, 0), time.dt);
    walker.fall += -20 * time.dt;
    target.position = at;
    target.moves = true;
}
`;
mkdirSync(work, { recursive: true });
writeFileSync(join(work, "main.purr"), game);
writeFileSync(join(work, "purr.packages"), `"${join(repo, "packages", "box3d").replaceAll("\\", "/")}"\n`);
const profile = join(work, "profile.json");
const run = spawnSync(purr, ["run", "--release", "--frames", String(frames), "--profile-warmup", String(warmup), "--profile", profile],
    { cwd: work, encoding: "utf8", env: { ...process.env, PURR_HIDDEN: "1" } });
if (run.status !== 0) {
    console.error(`bench_controllers: the game didn't run (exit ${run.status})\n${run.stdout}${run.stderr}`);
    process.exit(1);
}
const p = JSON.parse(readFileSync(profile, "utf8"));
const us = ms => `${(ms * 1000).toFixed(2).padStart(9)} us`;
console.log(`${walkers} walkers${steep ? " against a 60-degree slope" : ""}, ${p.frames.measured} ticks measured, ${p.metadata.threads} threads, optimized ${p.metadata.optimized}`);
console.log(`${us(p.cpu_work.mean_ms)}  the tick (p95 ${us(p.cpu_work.p95_ms).trim()})`);
const systems = p.systems.map(s => ({ name: s.source.name, ms: s.mean_frame_ms })).sort((a, b) => b.ms - a.ms);
const shown = new Set(systems.slice(0, 6).map(s => s.name));
for (const s of systems)
    if (shown.has(s.name) || /KnowOwnBody|ControllerApart/.test(s.name)) console.log(`${us(s.ms)}  ${s.name}`);
