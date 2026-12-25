// Only the rehearsal launches players, on Windows loopback. Preparing a
// pair just writes scripts for separately authorized device labs.
import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { join, resolve } from "node:path";
import { setTimeout as wait } from "node:timers/promises";
import { parseArgs } from "node:util";
import { launch } from "../../batch.mjs";
import { integratedTrial } from "../integrated-trial.mjs";
import { check, prepare, read } from "./scripts.mjs";

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
    site: { type: "string" }, region: { type: "string" }, creator: { type: "string" }, guest: { type: "string" },
    "creator-links": { type: "string" }, "guest-links": { type: "string" }, "external-drop": { type: "boolean" },
} });
const [action, root] = positionals;
const key = process.env.PURR_TRIAL_KEY;
delete process.env.PURR_TRIAL_KEY;
assert.ok(positionals.length === 2 && root && process.env.PURR_HIDDEN === "1" && !process.env.PURR_EXTERNAL_DIRS &&
    !process.env.FLY_APP_NAME && !process.env.PURR_TRIAL_PUBLISHER && !process.env.PURR_CONSENSUS_PUBLISHER_TOKEN,
    "Choose rehearse, prepare or check, with a work folder and no publisher credentials.");
if (action === "prepare") {
    assert.ok(!values.site && key && values.creator && values.guest && values["creator-links"] && values["guest-links"],
        "Supply PURR_TRIAL_KEY, both device build manifests and both expected link pairs.");
    console.log(prepare(root, {
        creator: { ...read(values.creator), links: values["creator-links"] },
        guest: { ...read(values.guest), links: values["guest-links"] },
    }, { key, region: values.region, externalDrop: values["external-drop"] }));
} else if (action === "check") {
    assert.ok(!key && !Object.keys(values).length);
    console.log(check(root));
} else {
    assert.ok(action === "rehearse" && process.platform === "win32" && !key && values.site && Object.keys(values).length === 1,
        "Use rehearse <versioned work directory> --site <local website checkout> on Windows.");
    const work = resolve(root);
    const player = read(join(work, "windows.json"));
    const { folder, room } = prepare(work, {
        creator: { ...player, links: "WebSocket,UDP" }, guest: { ...player, links: "UDP,WebSocket" },
    });
    await integratedTrial(resolve(values.site), room, player.build, 1800, async (port, _, project) => {
        const unset = Object.fromEntries(Object.keys(process.env)
            .filter(k => /^(?:PG|POSTGRES|DATABASE|REDIS|SUPABASE|PURR_CONSENSUS_|CONSENSUS_|FLY_|RELAY_|PURR_TRIAL_)|(?:^|_)(?:DB|DATABASE|SECRET|TOKEN|PASSWORD|PRIVATE_KEY)(?:_|$)/i.test(k))
            .map(k => [k, undefined]));
        const play = role => launch(join(work, "windows/Trial.exe"), ["-noaudio", "--script", "mobile"], {
            log: join(folder, role + ".log"), limit: 60, what: role,
            env: { ...unset, PURR_TRIAL_DIRECTORY: join(folder, role), PURR_TRIAL_PORT: String(port), PURR_CONSENSUS_TEST_PROJECT: project },
        });
        const creator = play("creator");
        let ended = false;
        creator.then(() => { ended = true; });
        while (!ended && !existsSync(join(folder, "creator", room, "join"))) await wait(50);
        const results = await Promise.all(ended ? [creator] : [creator, play("guest")]);
        for (const result of results) assert.equal(result.code, 0, "Inspect " + result.log);
        console.log(check(folder));
    });
}
