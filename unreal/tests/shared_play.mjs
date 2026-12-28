// purr_unreal_shared_play: the host's edits in every editor of its match. Two real Unreal
// editors with no window, a copy of the test's project each (as run.mjs built it), both at Play in one match on this machine
// (PurrSharedPlayTest.cpp does what is said here). Nothing is asked until the host saves. Then the other is, once.
//   node unreal/tests/shared_play.mjs --unreal <engine folder> --purr <purr> --work <run.mjs's folder>

import assert from "node:assert/strict";
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

import { createPurrLay } from "../../platform/tests/purrlay_local.mjs";
import { pair } from "./pair.mjs";

const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/shared_play.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const engine = join(need("--unreal"), "Engine"), purr = need("--purr"), work = need("--work"), project = join(work, "PurrTest"), port = 45963;
if (!existsSync(join(project, "Binaries"))) {
    console.log("SKIPPED: unreal/tests/run.mjs builds the project first");
    process.exit(0);
}
const source = join("Source", "PurrTest", "PurrDrifter.cpp"), header = join("Source", "PurrTest", "PurrDrifter.h");
const original = readFileSync(join(project, source), "utf8"), declared = readFileSync(join(project, header), "utf8");
const change = (text, from, to) => {
    assert(text.includes(from), `PurrDrifter no longer has "${from}"`);
    return text.replace(from, to);
};
const ruled = (rule) => change(original, "Rule = 1;", `// Of another length\n\tRule = ${rule};`);

const relay = await createPurrLay({});
const { editors, launch, lines, see, tell, until, end } = pair({ engine, purr, work, project, relay: relay.url, port });
const save = (editor, text, file = source) => writeFileSync(join(editor.root, file), text);
const both = (rule) => (f) => f.host.rule === rule && f.client.rule === rule;
const step = (text) => console.log(`ok   ${text}`);

try {
    // Its matches are what it asks for: no start flag has Play open or join one
    const hosted = (root) => {
        const settings = join(root, "Config", "DefaultGame.ini");
        writeFileSync(settings, readFileSync(settings, "utf8").replace("HostingMode=SinglePlayer", "HostingMode=PlayerHosted\nStartServerFlags=0\nStartClientFlags=0"));
    };
    const host = launch("host", hosted), client = launch("client", hosted);
    await until("both editors are up", () => true);
    for (const editor of [host, client]) await tell(editor, { do: "play" });
    await until("both have a match to play, and are in none", (f) => [f.host, f.client].every((g) => g.playing && g.state === 0 && !g.tick));
    const join_ = async () => {
        await tell(client, { do: "join" });
        await until("the client is in the match", (f) => f.client.state === 2 && !f.client.server && f.client.rule === f.host.rule);
        await delay(1500); // It says it has a tool
    };
    await tell(host, { do: "open" });
    await until("the host has a match", (f) => f.host.state === 2 && f.host.server);
    await join_();
    step("two editors play one match");

    await save(host, ruled(500));
    let f = await until("the client is asked", (f) => f.client.asks && /Waiting for Player \d+ to accept your edits/.test(f.host.notes));
    assert(!f.host.asks && f.host.rule === 1 && f.client.rule === 1, JSON.stringify(f));
    step("the host saves a method, and the other is asked before anything runs");
    const { notes } = f.host;
    await save(host, original);
    await delay(6000);
    await tell(client, { do: "press", button: "This match" });
    await delay(3000);
    f = await until("one undone meanwhile goes nowhere", () => true);
    assert(both(1)(f) && !f.host.notes.slice(notes.length).includes("sending"), JSON.stringify(f));
    await save(host, ruled(500));
    f = await until("the edit is in both", both(500));
    assert(!f.client.asks, JSON.stringify(f));
    assert(!readFileSync(join(client.root, source), "utf8").includes("500"), "the client's project changed");
    const { ticks } = f.client;
    f = await until("the match goes on", (f) => f.client.ticks > ticks + 60 && f.client.state === 2);
    step("said yes, both run it in the match that goes on, and the other's project is as it was");

    await save(host, ruled(900));
    f = await until("the next edit is in both", (f) => {
        assert(!f.client.asks, "asked again in the same match");
        return both(900)(f);
    });
    step("the next goes in with nobody asked");
    await save(host, change(declared, "UPROPERTY() int32 Ticks = 0;", "UPROPERTY() int32 Ticks = 0;\n\tUPROPERTY() int32 Extra = 0;"), header);
    f = await until("a new field waits, with why", (f) => /Your edit waits [^]*data changed/.test(f.host.notes));
    assert(both(900)(f), JSON.stringify(f));
    await save(host, declared, header);
    await save(host, ruled(300));
    await until("an edit after it goes in", both(300));
    step("a new UPROPERTY waits and says why, and an edit after it goes in");

    await save(client, ruled(700));
    await delay(6000);
    f = await until("the client's own waits", () => true);
    assert(both(300)(f), JSON.stringify(f));
    const leaves = async () => {
        await tell(client, { do: "leave" });
        await until("it left", (f) => f.client.state === 0);
        await tell(client, { do: "start" }); // A match of its own
    };
    await leaves();
    await until("...until it left", (f) => f.client.rule === 700 && f.host.rule === 300);
    step("a follower's own edit waits until it left the match");

    // The host alone again: its project's code at once. Both at the same, the other joins and says no
    for (const editor of [host, client]) await save(editor, original);
    await until("both have the project", both(1));
    await join_();
    await save(host, ruled(500));
    await until("the client is asked in the next match", (f) => f.client.asks);
    await tell(client, { do: "press", button: "No" });
    await until("the host is told", (f) => /said no to your edits/.test(f.host.notes));
    await delay(1000);
    f = await until("the edit is held", () => true);
    assert(both(1)(f), JSON.stringify(f));
    await leaves();
    await until("it goes in as they leave", (f) => f.host.rule === 500);
    step("No holds it for everyone, and it goes in once that player left");

    for (const editor of [host, client]) await save(editor, original);
    await until("both have the project again", both(1));
    await join_();
    await save(host, ruled(500));
    await until("the client is asked", (f) => f.client.asks);
    await tell(client, { do: "press", button: "Always in this project" });
    await until("the edit is in both", both(500));
    await leaves();
    await save(host, ruled(600));
    await until("the host's alone goes in at once", (f) => f.host.rule === 600);
    await save(client, ruled(600));
    await until("both have the same", both(600));
    await join_();
    await save(host, ruled(800));
    await until("nobody is asked in the next match", (f) => {
        assert(!f.client.asks, "asked after Always");
        return both(800)(f);
    });
    step("Always is for the next match too");
    for (const editor of [host, client]) {
        writeFileSync(join(editor.at, "do.json"), JSON.stringify({ do: "quit" }));
        await editor.ends;
    }
    console.log("PASSED");
} catch (e) {
    console.error(`FAIL ${e.message}`);
    await end();
    process.exitCode = 1;
} finally {
    relay.close();
}
process.exit(process.exitCode ?? 0);
