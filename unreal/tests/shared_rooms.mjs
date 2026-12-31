// purr_unreal_shared_rooms: edits in a Consensus room of two Unreal editors, each on its own copy
// of the test's project as run.mjs built it: what either saves goes into the match on both, joined with what the other did,
// and so does a value either changes in Details.
//   node unreal/tests/shared_rooms.mjs --unreal <engine folder> --purr <purr> --work <run.mjs's folder>

import assert from "node:assert/strict";
import { existsSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";

import { createConsensus } from "../../platform/tests/consensus_local.mjs";
import { pair } from "./pair.mjs";

const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/shared_rooms.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const engine = join(need("--unreal"), "Engine"), purr = need("--purr"), work = need("--work"), project = join(work, "PurrTest");
if (!existsSync(join(project, "Binaries"))) {
    console.log("SKIPPED: unreal/tests/run.mjs builds the project first");
    process.exit(0);
}
const source = join("Source", "PurrTest", "PurrDrifter.cpp"), original = readFileSync(join(project, source), "utf8");
const with_ = (rule, pace) => {
    assert(original.includes("Rule = 1;") && original.includes("Pace = 1;"), "PurrDrifter isn't as this test knows it");
    return original.replace("Rule = 1;", `Rule = ${rule};`).replace("Pace = 1;", `Pace = ${pace};`);
};
const lay = await createConsensus({ projects: [], regions: ["local"] });
const { launch, tell, until, end } = pair({ engine, purr, work, project, relay: lay.url });
const save = (editor, text) => writeFileSync(join(editor.root, source), text);
const both = (rule, pace) => (f) => [f.one, f.two].every((g) => g.rule === rule && g.pace === pace);
const step = (text) => console.log(`ok   ${text}`);

try {
    // The project's other classes use what no Consensus room can have (state only some players see, the past): built already,
    // their source stays out of both copies, whose match is then PurrDrifter's
    const plain = (root) => {
        const module = join(root, "Source", "PurrTest");
        for (const name of readdirSync(module)) if (!/^PurrDrifter\.|\.Build\.cs$/.test(name)) rmSync(join(module, name), { recursive: true });
        const settings = join(root, "Config", "DefaultGame.ini");
        writeFileSync(settings, readFileSync(settings, "utf8").replace("MaxRewind=0.5", "MaxRewind=0").replace("HostingMode=SinglePlayer", "HostingMode=Consensus"));
    };
    const one = launch("one", plain), two = launch("two", plain);
    await until("both editors are up", () => true);
    for (const editor of [one, two]) await tell(editor, { do: "play" });
    // Play has each in the project's test room, by the start flags as they come
    let f = await until("two in a room", (f) => f.one.state === 2 && !f.one.server && f.one.room && f.two.state === 2 && !f.two.server && f.two.room === f.one.room);
    step("two editors play in one room");

    await save(one, with_(500, 1));
    f = await until("the other is asked", (f) => f.two.asks);
    assert(!f.one.asks && both(1, 1)(f) && /Another player changed the game's code/.test(f.two.notes), JSON.stringify(f));
    await tell(two, { do: "press", button: "This match" });
    f = await until("the edit is in both", both(500, 1));
    assert(readFileSync(join(two.root, source), "utf8") === original, "the other's project changed");
    step("said yes, both run the edit, and the other's project is as it was");

    await save(two, with_(1, 700));
    await until("the first is asked", (f) => f.one.asks);
    await tell(one, { do: "press", button: "This match" });
    await until("both edits are in both", both(500, 700));
    step("the other's edit of the same file goes in beside it");

    await save(one, original);
    await until("the first's is taken back alone", both(1, 700));
    await save(one, with_(1, 900));
    await until("the last save of a line both changed", both(1, 900));
    f = await until("who changed it is told", (f) => /changed the same lines of/.test(f.one.notes));
    const { ticks } = f.two;
    f = await until("the match goes on", (f) => f.two.ticks > ticks + 60);
    assert(f.one.state === 2 && f.two.state === 2 && !lay.apart, JSON.stringify([f, lay.apart]));
    step("an edit is undone alone, and of one line both changed the last save counts");

    await until("both can change its values", (f) => !f.one.fixed && !f.two.fixed);
    for (const [editor, ticks] of [[one, 1000000], [two, 2000000]]) {
        await tell(editor, { do: "ticks", ticks });
        f = await until(`both have ${ticks}`, (f) => f.one.ticks >= ticks && f.two.ticks >= ticks);
    }
    await until("the match goes on", (n) => n.two.ticks > f.two.ticks + 60);
    assert(!lay.apart, JSON.stringify([f, lay.apart]));
    step("a value changed in one's Details is changed in both");
    for (const editor of [one, two]) {
        writeFileSync(join(editor.at, "do.json"), JSON.stringify({ do: "quit" }));
        await editor.ends;
    }
    console.log("PASSED");
} catch (e) {
    console.error(`FAIL ${e.message}`);
    await end();
    process.exitCode = 1;
} finally {
    lay.close();
}
process.exit(process.exitCode ?? 0);
