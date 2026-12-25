// A game another program runs (purrc --embed), as a development build and as a release: Unity's
// editor plays the first and a player is the second, and the two play one match unless the game has `dev` code.
//
//   node dev_embed_test.mjs <purrc>

import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const purrc = process.argv[2];
const folder = mkdtempSync(join(tmpdir(), "purr-dev-embed-"));

const game = `component Gun { int ammo = 1; }
component Crate { int hp = 2; local int seen; }
event Hit { int amount; }
singleton Score { int points; }
scene Main { }
event(EarlySpawned) SetUp(with Main) { Spawn(Gun, Crate); }
system Tick(Gun gun, Crate crate, mut Score score) { if (gun.ammo > crate.hp) this.Send(Hit { amount = 1 }); score.points += 0; }
event(Hit hit) Hurt(mut Gun gun) { gun.ammo -= hit.amount; }
command(int by) Reload(mut Gun gun, PlayerID sender) { gun.ammo += by; }
`;

// Written before the rest, so nothing of it may move what every build has
const cheats = `dev event Cheated { int amount; }
dev struct Refill { int amount; }
dev component Range { int targets = 3; local int lit; Refill refill; }
dev singleton Cheats { int used; }
dev command(int amount) Ammo(mut Gun gun, PlayerID sender) { gun.ammo += amount; this.Send(Cheated { amount = amount }); }
dev event(Cheated cheated) Counted(mut Cheats cheats) { cheats.used += cheated.amount; }
dev event(EarlySpawned) SetRange(with Main) { Spawn(Range); }
dev system Ranges(mut Range range) { range.targets += 0; }
dev view DrawRange(Range range) { Debug.Log("range"); }
`;

function build(name, text, ...options) {
    const source = join(folder, `${name}.purr`), out = join(folder, name);
    mkdirSync(out);
    writeFileSync(source, text);
    const run = spawnSync(purrc, [source, "--embed", "--layout", "-o", out, "--name", "game", ...options], { encoding: "utf8" });
    assert.equal(run.status, 0, `${name}: ${run.stderr}`);
    const code = readFileSync(join(out, "game.c"), "utf8"), identity = readFileSync(join(out, "game_identity.c"), "utf8");
    return {
        code, identity,
        simulation: /PURR_SIMULATION_ID "(\w+)"/.exec(identity)[1],
        types: /purr_game_types_hash = (\w+);/.exec(code)?.[1],
        names: Buffer.from(/purr_game_identity_names\[\d+\] = \{([^}]*)\}/.exec(identity)[1].split(",").map(Number)).toString(),
    };
}

try {
    const plain = build("plain", game), plainDev = build("plain_dev", game, "--dev");
    assert.equal(plainDev.simulation, plain.simulation, "a game with no dev code is one simulation in both builds");
    assert.ok(plain.types, "the generated C has the types' hash");
    assert.equal(plainDev.types, plain.types, "...with the same types");
    assert.equal(plainDev.identity, plain.identity, "...and the same identity");
    assert.doesNotMatch(plainDev.code, /PurrSetField/, "another program has its own inspector: no player may set a field");

    const release = build("cheats", cheats + game), dev = build("cheats_dev", cheats + game, "--dev");
    assert.equal(release.simulation, plain.simulation, "a release build is the game without its dev code");
    assert.doesNotMatch(release.code, /Cheat|Range|Refill/, "...and has nothing of it");
    assert.notEqual(dev.simulation, release.simulation, "a development build of a game with dev code is another simulation");
    assert.equal(dev.types, release.types, "the C# written of the game's types is one for both builds");
    assert.match(dev.code, /purr_run_view_DrawRange\(/, "a dev view is in the development build");
    assert.match(dev.code, /purr_dev_shown\[1\] = \{1\};/, "...and shown from the start: another program has no menu of them");

    // What a refused joiner is told (purr/simulation_parts.h): both builds name what differs, a game with none doesn't
    assert.match(dev.names, /DEVELOPMENT_BUILD/, "a development build with dev code names it");
    assert.match(release.names, /DEVELOPMENT_BUILD/, "...and so does its release");
    assert.doesNotMatch(plain.names, /DEVELOPMENT_BUILD/, "...and a game with none doesn't");
    console.log("dev_embed: passed");
} finally {
    rmSync(folder, { recursive: true, force: true });
}
