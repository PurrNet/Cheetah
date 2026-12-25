import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import test from "node:test";
import { fileURLToPath } from "node:url";

const supervisor = fileURLToPath(new URL("./standalone.mjs", import.meta.url));
const project = "pk_pub_" + "1".repeat(64), publisher = "pcp_" + "2".repeat(64);
const local = ["--site", "fixture", "--registered", "--reconnect"];
const hosted = ["--hosted", "--player", "fixture", "--registered", "--reconnect"];
const release = ["--editor", "Unity", "--work", "fixture", "--purrnet-tag", "v1.27.0-beta.13", "--cheetah-tag", "v0.16.0"];

test("the trial refuses misplaced credentials before opening a project or starting a player", () => {
    for (const [args, key, token] of [
        [local, project, publisher],
        [[...local, ...release, "--publish"], project, publisher],
        [[...hosted, ...release], project, undefined],
        [[...local, ...release, "--purrnet-tag", "dev"], undefined, undefined],
        [[...local, ...release, "--cheetah-tag", "v1.2.3#other"], undefined, undefined],
        [[...local, ...release, "--purr", "local"], undefined, undefined],
        [[...local, ...release, "--clean"], undefined, undefined],
        [local, undefined, publisher],
        [hosted, project, publisher],
        [[...hosted, "--publish"], project, publisher],
        [[...local, "--publish"], project, undefined],
        [[...local, "--publish"], undefined, publisher],
        [[...local, "--publish", "--player", "fixture"], project, publisher],
        [["--site", "fixture", "--reconnect", "--publish"], project, publisher],
        [[...hosted, "--integrated"], project, undefined],
        [[...hosted, "--region", "https://example.invalid/"], project, undefined],
        [[...local, "--region", "france"], undefined, undefined],
        [[...local, "--integrated"], undefined, undefined],
        [["--integrated", "--reconnect", "--site", "fixture"], project, undefined],
        [["--integrated", "--reconnect", "--site", "fixture"], undefined, publisher],
    ]) {
        const run = spawnSync(process.execPath, [supervisor, ...args], {
            windowsHide: true, timeout: 10000, encoding: "utf8",
            env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", FLY_APP_NAME: undefined,
                PURR_TRIAL_KEY: key, PURR_TRIAL_PUBLISHER: token },
        });
        assert.equal(run.status, 1);
        assert.equal(run.stdout, "");
        assert.match(run.stderr, /^unity tests: node unity\/tests\/consensus\/standalone\.mjs /);
        for (const value of [project, publisher]) assert.ok(!run.stderr.includes(value));
    }
});
