// The types' hash (purr_game_types_hash) is of what a Unity project's generated C# is written from. That C# has nothing
// of a simulated class, which is the project's own class and reads its state by the schema's offsets, so a state field
// more leaves the hash, and Unity has nothing to compile a second time. What the C# does lay out still changes it.
//
//   node csharp_state_types_test.mjs <purrc>

import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const purrc = process.argv[2];
const root = mkdtempSync(join(tmpdir(), "purr-csharp-state-"));
let builds = 0;

// The project's C# as it is lowered: Walker, a simulated class; Gauge, a component that isn't one
function game({ state = "", local = "", gauge = "", event = "", own = "", classes = ["Game.Walker"] } = {}) {
    const folder = join(root, `${builds++}`, "Library", "Purr", "csharp"), out = join(folder, "out");
    mkdirSync(out, { recursive: true });
    const source = join(folder, "Assembly-CSharp.purr");
    const text = `namespace Game
{
    component Walker { float speed = 2; ${state} local int seen; ${local} }
    component Gauge { int level = 1; ${gauge} }
    event Hit { int amount; ${event} }
    singleton Score { int points; }
    system Tick(mut Walker walker, Gauge gauge, mut Score score) { walker.speed += gauge.level; score.points += 0; this.Send(Hit { amount = 1 }); }
}
scene Main { }
event(EarlySpawned) SetUp(with Main) { Spawn(Game.Walker, Game.Gauge); }
${own}
`;
    writeFileSync(source, text);
    writeFileSync(`${source}.map`, text.split("\n").map((_, i) => `${i + 1}\tAssets/Game.cs\t${i + 1}\t1\n`).join(""));
    if (classes) {
        writeFileSync(join(folder, "Assembly-CSharp.identities.json"), `{ "version": 1, "assembly": "Assembly-CSharp",\n  "identities": [\n${
            classes.map(c => `    { "name": "${c}", "class": "${c}", "file": "Assets/Game.cs", "line": 3, "transform": false,\n      "fields": [\n`
                + `        { "name": "Game.Gauge", "key": "speed", "kind": "state", "serialized": true, "shape": 0 }\n      ] }`).join(",\n")}\n  ] }\n`);
    }
    const run = spawnSync(purrc, [source, "--embed", "--layout", "-o", out, "--name", "game"], { encoding: "utf8" });
    assert.equal(run.status, 0, run.stderr);
    const code = readFileSync(join(out, "game.c"), "utf8"), identity = readFileSync(join(out, "game_identity.c"), "utf8");
    return { types: /purr_game_types_hash = (\w+);/.exec(code)[1], simulation: /PURR_SIMULATION_ID "(\w+)"/.exec(identity)[1] };
}

try {
    const before = game(), field = game({ state: "int health = 3;" });
    assert.notEqual(field.simulation, before.simulation, "a state field more is another simulation");
    assert.equal(field.types, before.types, "a state field of a simulated class leaves the types' hash, and the C#, as they were");
    assert.equal(game({ state: "int health = 4;" }).types, before.types, "...and so does its default");

    for (const [what, change] of [
        ["a local field of the class", { local: "local int heard;" }],
        ["a field of a component that is no simulated class", { gauge: "int most;" }],
        ["an event's field", { event: "int by;" }],
        ["a component of the project's own", { own: "component Lamp { int lit; }\nsystem Lamps(mut Lamp lamp) { lamp.lit += 1; }" }],
    ]) assert.notEqual(game(change).types, before.types, `${what} is in the C#, or may be`);

    // Without the lowering's word for it, the component is as any other
    assert.notEqual(game({ classes: null }).types, game({ classes: null, state: "int health = 3;" }).types, "no list of classes");
    assert.notEqual(game({ classes: ["Walker"] }).types, game({ classes: ["Walker"], state: "int health = 3;" }).types, "another class's name");
    console.log("csharp_state_types: passed");
} finally {
    rmSync(root, { recursive: true, force: true });
}
