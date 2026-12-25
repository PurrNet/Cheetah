// Only creates an unlinked trial player. No registration, deployment or device access.
import assert from "node:assert/strict";
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { arguments_, copyProject, explain, fail, launch, needsModule, tools, withPurrNet } from "../../batch.mjs";
import { simulationIdentity } from "../identity.mjs";

const usage = "node unity/tests/consensus/mobile/build.mjs --target windows|android|ios --editor <Unity> --purr <purr> --purrnet <package> --work <folder> [--scripts-only]";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--target"], ["--scripts-only"], { limit: 1800 }, usage);
const scripts = !!options["scripts-only"];
const target = options.target;
if (!["windows", "android", "ios"].includes(target) || !options.purrnet || process.env.PURR_HIDDEN !== "1" ||
    process.env.PURR_EXTERNAL_DIRS || process.env.FLY_APP_NAME) fail(usage);
const { editor, purr, limit } = tools(options, usage);
const [module, platform, name, hub] = {
    windows: ["windowsstandalonesupport", "Win64", "windows/Trial.exe", "Windows"],
    android: ["AndroidPlayer", "Android", "Trial.apk", "Android"],
    ios: ["iOSSupport", "iOS", "ios", "iOS"],
}[target];
needsModule(editor, module, `${hub} Build Support`, `a ${target} player`);
const { copy, work } = copyProject(editor, options.work, false, join(import.meta.dirname, "../project"), purr, "mobile-" + target);
withPurrNet(editor, copy, options.purrnet);
mkdirSync(join(copy, "Assets/Editor"), { recursive: true });
for (const [from, to] of [["BuildMobile.cs", "Editor/BuildMobile.cs"], ["MobileTrial.cs", "MobileTrial.cs"],
    ["../StandaloneTrial.cs", "StandaloneTrial.cs"], ["../PilotFinish.cs", "Game/PilotFinish.cs"]])
    copyFileSync(join(import.meta.dirname, from), join(copy, "Assets", to));
const out = scripts ? mkdtempSync(join(work, target + "-scripts-")) : join(work, name);
const unset = Object.fromEntries(Object.keys(process.env)
    .filter(k => /^(?:PG|POSTGRES|DATABASE|REDIS|SUPABASE|PURR_CONSENSUS_|CONSENSUS_|FLY_|RELAY_|PURR_TRIAL_)|(?:^|_)(?:DB|DATABASE|SECRET|TOKEN|PASSWORD|PRIVATE_KEY)(?:_|$)/i.test(k))
    .map(k => [k, undefined]));
for (const [step, method] of [["game", "PurrNet.Cheetah.Editor.PurrBuild.Batch"], ["build", "BuildMobile.Run"]]) {
    const run = await launch(editor, ["-projectPath", copy, "-buildTarget", platform, "-quit", "-executeMethod", method],
        { log: join(work, target + "-" + step + ".log"), limit, what: target + " " + step,
            env: { ...unset, PURR_COMMAND: purr, PURR_MOBILE_TRIAL_OUTPUT: out, PURR_MOBILE_TRIAL_SCRIPTS: scripts ? "1" : undefined } });
    if (run.code !== 0) throw new Error(explain(run));
}
if (scripts) {
    const app = readFileSync(join(out, "Assembly-CSharp.dll"));
    const transport = readFileSync(join(out, "PurrNet.Cheetah.Transports.dll"));
    assert.ok(app.includes("MobileTrial"));
    assert.equal(app.includes(Buffer.from("PURR_CONSENSUS_TEST_PROJECT", "utf16le")), target === "windows",
        "Only the desktop rehearsal should reference the loopback project.");
    assert.ok(transport.includes("PurrConsensusNetwork"), "Missing PurrConsensusNetwork in player scripts");
    console.log("Compiled only " + target + " player scripts in " + out);
    process.exit(0);
}
const [build, seats] = readFileSync(join(copy, "Library/PurrPlayer", target, "player.simulation"), "utf8").split("\n");
assert.equal(build, simulationIdentity(copy));
assert.equal(seats, "8");
if (target === "android") assert.ok(readFileSync(out).includes("lib/arm64-v8a/libpurr_game.so"));
else if (target === "ios") assert.ok(existsSync(join(out, "Libraries/Purr/sources.txt")));
else assert.ok(existsSync(out));
writeFileSync(join(work, target + ".json"), JSON.stringify({ target, build }) + "\n");
console.log("Built " + out + " for simulation " + build);
