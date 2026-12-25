// What a call at a loop's row costs beside the same line written by hand: each pair of
// systems goes over the same units, one calling a function `at row.entity`, the other with what purrc is to make of it.
//
//     node tools/bench_given.mjs --purr <an installed purr> [--units 20000] [--frames 600]
//
// Prints each system's mean time in microseconds a tick, from `purr run --release --profile`.
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";

const word = (name, none) => {
    const at = process.argv.indexOf(`--${name}`);
    return at < 0 ? none : process.argv[at + 1];
};
const purr = word("purr"), units = Number(word("units", 20000)), frames = Number(word("frames", 600));
if (!purr) {
    console.error("say which purr: node tools/bench_given.mjs --purr <folder>/bin/purr.exe");
    process.exit(2);
}

// What each line is, called and by hand. `query`: what the loop by hand has of its rows
const pairs = {
    Reads: { call: "tally.all += Unit_worth() at row.entity;", hand: "tally.all += row.unit.hp;", query: "Unit unit" },
    ReadsAny: {
        call: "tally.all += Unit_worth_any() at row.entity;",
        hand: "tally.all += world.Has<Elite>(row.entity) ? row.unit.hp * 2 + world.Get<Elite>(row.entity).extra : row.unit.hp;", query: "Unit unit",
    },
    Changes: { call: "Unit_hit(1) at row.entity;", hand: "world.Edit<Unit>(row.entity, held) { held.hits += 1; }", query: "with Unit" },
    ChangesAny: {
        call: "Unit_hit_any(1) at row.entity;",
        hand: "if (world.Has<Elite>(row.entity)) world.Edit<Unit>(row.entity, held) { held.hits += 2; } else world.Edit<Unit>(row.entity, held) { held.hits += 1; }",
        query: "with Unit",
    },
    Values: {
        call: "tally.all += Unit_hurt(1) at row.entity;",
        hand: "mut int now = 0; world.Edit<Unit>(row.entity, held) { held.hits += 1; now = held.hits; } tally.all += now;", query: "with Unit",
    },
    Tests: {
        call: "if ((Unit_hurt(1) at row.entity) % 2 == 0) tally.all += 1;",
        hand: "mut int now = 0; world.Edit<Unit>(row.entity, held) { held.hits += 1; now = held.hits; } if (now % 2 == 0) tally.all += 1;", query: "with Unit",
    },
};
let game = `settings { title = "bench given"; }
scene Main { }
component Unit { int hp = 3; int hits; }
component Elite { int extra = 1; }
singleton Tally { int all; }
int Unit_worth() given (Unit self) { return self.hp; }
int Elite_worth() given (Unit self, Elite elite) { return self.hp * 2 + elite.extra; }
int Unit_worth_any() given (Entity<Unit> of) = Elite: Elite_worth, Unit_worth;
void Unit_hit(int by) given (mut Unit self) { self.hits += by; }
void Elite_hit(int by) given (mut Unit self) { self.hits += by * 2; }
void Unit_hit_any(int by) given (Entity<Unit> of) = Elite: Elite_hit, Unit_hit;
int Unit_hurt(int by) given (mut Unit self) { self.hits += by; return self.hits; }
event(EarlySpawned) Start(with Main)
{
    for (int i = 0; i < ${units}; i++)
    {
        if (i % 4 == 0) Spawn(Unit, Elite);
        else Spawn(Unit);
    }
}
// The first of a tick to change the units copy what the last tick's world still has of them, and are none of what is measured
[Tick] system First(query (with Unit) units, mut World world) { foreach (var row in units) { world.Edit<Unit>(row.entity, held) { held.hits += 1; } } }
[Tick] system Second(query (with Unit) units, mut World world) { foreach (var row in units) { world.Edit<Unit>(row.entity, held) { held.hits += 1; } } }
`;
for (const [name, { call, hand, query }] of Object.entries(pairs)) game +=
    `[Tick] system ${name}Called(query (with Unit) units, mut Tally tally) { foreach (var row in units) { ${call} } }\n` +
    `[Tick] system ${name}ByHand(query (${query}) units, mut Tally tally, mut World world) { foreach (var row in units) { ${hand} } }\n`;

const folder = mkdtempSync(join(tmpdir(), "purr-bench-given-")), measured = join(folder, "profile.json");
try {
    mkdirSync(join(folder, "game"));
    writeFileSync(join(folder, "game", "game.purr"), game);
    const ran = spawnSync(resolve(purr), ["run", join(folder, "game"), "--release", "--frames", String(frames), "--profile", measured],
        { encoding: "utf8", windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1" } });
    if (ran.status !== 0) throw new Error(`purr run ended with ${ran.status}:\n${ran.stdout}${ran.stderr}`);
    const took = Object.fromEntries(JSON.parse(readFileSync(measured, "utf8")).systems.map((one) => [one.source.name, one.mean_call_ms * 1000]));
    const said = (name) => took[name] === undefined ? "none" : took[name].toFixed(1);
    console.log(`${units} units, microseconds a tick`.padEnd(40) + "called".padStart(10) + "by hand".padStart(10));
    for (const name of Object.keys(pairs)) console.log(name.padEnd(40) + said(`${name}Called`).padStart(10) + said(`${name}ByHand`).padStart(10));
} finally {
    rmSync(folder, { recursive: true, force: true });
}
