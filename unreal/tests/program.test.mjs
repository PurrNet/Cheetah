// When one of Unreal's programs is started again (program.mjs), with how each start of it ends given by the test
import assert from "node:assert/strict";
import { test } from "node:test";

import { run } from "./program.mjs";

const starting = "LogInit: Display: Running engine for game: Any\n", plugins = "LogPluginManager: Mounting Engine plugin Any\n";
const crash = (out) => ({ code: null, signal: "SIGSEGV", why: "Unreal was ended by SIGSEGV", out });
const passes = { code: 0, signal: null, why: null, out: starting + plugins };

// The exit code of an Unreal whose starts end so, one after another, and how often it was started
async function started(...ends) {
    let times = 0;
    return { code: await run("Unreal", "Unreal", [], "log", 1, {}, undefined, async () => ends[times++]), times };
}

test("an engine that crashes before it has a plugin is started once more", async () => {
    assert.deepEqual(await started(crash(starting), passes), { code: 0, times: 2 });
});

test("...and no more than once", async () => {
    assert.deepEqual(await started(crash(starting), crash(starting), passes), { code: 1, times: 2 });
});

test("a crash with the plugins there fails", async () => {
    assert.deepEqual(await started(crash(starting + plugins), passes), { code: 1, times: 1 });
});

test("another program's crash fails", async () => {
    assert.deepEqual(await started(crash("purr\n"), passes), { code: 1, times: 1 });
});

test("a build tool that lost the race for its log is started again", async () => {
    assert.deepEqual(await started({ code: 1, signal: null, why: "", out: "BackupLogFile" }, passes), { code: 0, times: 2 });
});
