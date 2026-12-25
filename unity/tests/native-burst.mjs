// Isolated Unity PlayMode comparison. Keep the editor and release code paths separate,
// and verify the host never replaced the library we asked it to measure.
import { createHash } from "node:crypto";
import { spawnSync } from "node:child_process";
import { copyFileSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { arguments_, copyProject, explain, fail, launch, nothingLeft, results, say, tools, withPurrNet } from "./batch.mjs";

const usage = "node unity/tests/native-burst.mjs --editor <Unity> --purr <installed purr> --purrnet <PurrNet package> --work <scratch>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit"], ["--clean"], { limit: "480" }, usage);
const { editor, purr, limit } = tools(options, usage);
const { work, copy } = copyProject(editor, options.work, options.clean, undefined, purr, "Burst");
withPurrNet(editor, copy, options.purrnet);
for (const [file, folder] of [["Kernels.cs", "Game"], ["NativeBurstTests.cs", "Tests/Play"]]) {
    copyFileSync(new URL(`native-burst/${file}`, import.meta.url), join(copy, "Assets", folder, file));
}

async function run(name, args, release = "") {
    const result = await launch(editor, ["-projectPath", copy, ...args], {
        log: join(work, name + ".log"), limit, env: { PURR_COMMAND: purr, PURR_BENCH_RELEASE: release }, what: name,
    });
    nothingLeft(copy);
    if (result.code !== 0) fail(`${name} ended with ${result.code}\n${explain(result)}`);
    return readFileSync(result.log, "utf8");
}

const dir = join(copy, "Library", "Purr");
function libraries(folder) {
    return readdirSync(folder).filter(file => /^game-\d+\.(dll|so|dylib)$/.test(file))
        .sort((a, b) => parseInt(b.slice(5)) - parseInt(a.slice(5))).map(file => join(folder, file));
}

function hash(file) {
    return createHash("sha256").update(readFileSync(file)).digest("hex");
}

await run("benchmark-build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
const packages = JSON.parse(readFileSync(join(copy, "Packages", "packages-lock.json"), "utf8"));
const burst = packages.dependencies["com.unity.burst"];
if (!burst) fail("Missing com.unity.burst");
say("Burst " + burst.version);

const development = hash(libraries(dir)[0]);
for (const mode of ["editor", "release"]) {
    let release = "";
    if (mode === "release") {
        const built = spawnSync(purr, ["unity", "Assets", "-o", "Library/BurstRelease", "--assets", "Assets",
            "--release", "--dev", "--batch"], { cwd: copy, windowsHide: true, stdio: "inherit", timeout: limit * 1000 });
        if (built.status !== 0) fail("Release build failed");
        release = libraries(join(copy, "Library", "BurstRelease"))[0];
        if (hash(release) === development) fail("Editor and release libraries match. Retry with --clean to discard the scratch project.");
    }
    const before = release ? hash(release) : development;
    const name = "burst-" + mode;
    const file = join(work, name + ".xml");
    rmSync(file, { force: true });
    const log = await run(name, ["-runTests", "-testPlatform", "PlayMode", "-testResults", file, "-testFilter", "NativeBurstTests"], release);
    const selected = libraries(dir)[0];
    if (hash(selected) !== before) fail(`Unity replaced the ${mode} library during the test.`);
    if (release) rmSync(selected); // Only this test copy's staged library, after the editor exited.
    const tested = results(file);
    if (tested?.passed !== 2 || tested.total !== 2) fail(`Expected two passing tests. See ${file}`);
    const lines = [...new Set(log.split(/\r?\n/).filter(l => l.startsWith("[measured] ")))];
    // One description, 16 direct timings per size and four worker timings per size.
    if (lines.length !== 1 + 16 * 4 + 4 * 3) fail(`Incomplete measurements. See ${name}.log`);
    writeFileSync(join(work, name + ".txt"), lines.join("\n") + "\n");
    for (const line of lines) console.log(`${mode} ${line}`);
}
