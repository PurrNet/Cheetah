// Edits in a Consensus room of two Unity editors: two copies of a small project, an editor on
// each, and PurrLay's Consensus as platform/tests/consensus_local.mjs has it, all on 127.0.0.1. What the tests do is in
// shared-rooms/project/Assets/Tests/SharedRoomTests.cs, and here the relay is asked whether both machines' worlds were
// the same at every tick.
//
//   node unity/tests/shared_rooms.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package>
//       --work <folder> [--only build|play] [--limit <seconds a launch may take, 1800>] [--clean]

import { mkdtempSync, rmSync } from "node:fs";
import { randomBytes } from "node:crypto";
import { join } from "node:path";
import { createConsensus } from "../../platform/tests/consensus_local.mjs";
import { arguments_, copyProject, explain, fail, launch, named, results, say, tools, withPurrNet } from "./batch.mjs";

named("unity shared rooms");
const usage = "node unity/tests/shared_rooms.mjs --editor <Unity> --purr <purr> --purrnet <package> --work <folder> [--only build|play]";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--only"], ["--clean"], { limit: "1800" }, usage);
const { editor, purr, limit } = tools(options, usage);
const roles = ["one", "two"].map(role => {
    const { copy, work } = copyProject(editor, options.work, options.clean, join(import.meta.dirname, "shared-rooms/project"), purr, role);
    withPurrNet(editor, copy, options.purrnet);
    return { role, copy, work };
});
const project = "pk_pub_" + randomBytes(32).toString("hex");
const start = ({ role, copy, work }, step, args, env = {}) => launch(editor, ["-projectPath", copy, ...args],
    { log: join(work, `${role}-${step}.log`), limit, what: `${role} ${step}`, env: { PURR_COMMAND: purr, PURR_PROJECT_KEY: undefined, ...env } });

if (options.only !== "play") {
    for (const built of await Promise.all(roles.map(r => start(r, "build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"])))) {
        if (built.code !== 0) fail(explain(built));
    }
}
if (options.only !== "build") {
    const lay = await createConsensus({ projects: [project], regions: ["local"] });
    const signals = mkdtempSync(join(roles[0].work, "signals-"));
    const played = await Promise.all(roles.map(async r => {
        const file = join(r.work, `${r.role}-results.xml`);
        rmSync(file, { force: true });
        const ran = await start(r, "play", ["-runTests", "-testPlatform", "PlayMode", "-testResults", file],
            { SHARED_ROOMS_ROLE: r.role, SHARED_ROOMS_SIGNALS: signals, PURR_RELAY: lay.url, PURR_CONSENSUS_TEST_PROJECT: project });
        return { ...r, ran, tests: results(file) };
    }));
    const said = { whispers: lay.whispers, reports: lay.reports, apart: lay.apart };
    lay.close();
    rmSync(signals, { recursive: true, force: true });
    const wrong = played.filter(({ ran, tests }) => ran.code !== 0 || !tests?.total || tests.total !== tests.passed);
    if (wrong.length) fail(wrong.map(({ role, ran, tests }) => `${role} failed. ${tests?.failures.join("\n") ?? ""}\n${explain(ran)}`).join("\n\n"));
    if (said.apart) fail(`the worlds differ: ${said.apart}`);
    if (!said.whispers || !said.reports) fail(`nothing went between the editors: ${JSON.stringify(said)}`);
    say(`both passed: ${said.whispers} messages between the editors, ${said.reports} ticks' hashes compared`);
}
