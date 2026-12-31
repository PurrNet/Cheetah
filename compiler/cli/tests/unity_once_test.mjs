// `purr unity ...` asked again with nothing changed writes nothing and says so (build.c: the record a
// once-build leaves, UNITY_BUILT_FILE), and builds again for each thing a build is made of: a prefab, the game's
// code, a file an asset names, the installation, an output that went. It leaves which purr built the game beside it
// (made-by), which is what the game's library says of itself, and takes away the libraries before the newest.
// Each build repeats warnings, including one with nothing to do. With the controlled compiler of
// build_overlap_test.mjs standing for clang, and tests/unity_schema_library.c for the game's library, as
// unity_schema_test.mjs has them: purr reads the project, lowers the game and writes its C for real.
import { spawn } from "node:child_process";
import { closeSync, cpSync, existsSync, mkdirSync, mkdtempSync, openSync, readFileSync, readdirSync, rmSync, statSync, utimesSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";

const [purr, compiler, library, fixture, sample, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const tools = join(root, "tools", "bin"), events = join(root, "events");
for (const folder of [bin, tools, events]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
const embedLibrary = process.platform === "win32" ? "purr_embed.dll" : process.platform === "darwin" ? "libpurr_embed.dylib" : "libpurr_embed.so";
cpSync(purr, join(bin, `purr${suffix}`));
cpSync(compiler, join(tools, `clang${suffix}`));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
// Files are written with times of their own, each later than the last: two writes of one size within the file system's
// tick are one to a stamp
let clock = Date.parse("2021-01-01T00:00:00Z");
function put(path, text) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    clock += 60000;
    utimesSync(path, new Date(clock), new Date(clock));
}
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");

const project = join(root, "project"), assets = join(project, "Assets");
cpSync(fixture, project, { recursive: true });
put(join(project, "ProjectSettings", "ProjectVersion.txt"), "m_EditorVersion: 6000.0.0f1\n"); // A Unity project's Assets, to purr
const game = readFileSync(join(assets, "Game.purr"), "utf8");
put(join(assets, "rules.txt"), "one\n");
put(join(assets, "Game.purr"), game + "\nasset string rules = \"rules.txt\";\n");
const schema = join(root, "given.json");
writeFileSync(schema, readFileSync(sample, "utf8").replaceAll('"Spinner"', '"Health"').replace(/"tickRate":(\d+),/, '"tickRate":$1,"numbers":"00000000000000AB",'));

const env = { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_LIBRARY: library,
    PURR_TEST_UNITY_SCHEMA: schema, LLVM_ROOT: dirname(tools), PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}` };
delete env.PURRC_TIMES;

function run(args, input = "") {
    const child = spawn(join(bin, `purr${suffix}`), args, {
        env, cwd: project, windowsHide: true,
        stdio: [input ? "pipe" : "ignore", "pipe", "pipe"],
    });
    let said = "";
    child.stdout.on("data", data => said += data);
    child.stderr.on("data", data => said += data);
    if (input) {
        child.stdin.on("error", () => {});
        child.stdin.end(input);
    }
    // A limit for a run that hangs, which ends when purr does: the whole test has taken 200 s on a loaded machine
    const timer = setTimeout(() => child.kill(), 240000);
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => { clearTimeout(timer); accept({ code, said }); });
    });
}

// Every file under `folders`, by its size and time
function snapshot(...folders) {
    const files = new Map();
    function walk(folder) {
        for (const entry of readdirSync(folder, { withFileTypes: true })) {
            const path = join(folder, entry.name);
            if (entry.isDirectory()) walk(path);
            else {
                const info = statSync(path, { bigint: true });
                files.set(path, `${info.size}:${info.mtimeNs}`);
            }
        }
    }
    for (const folder of folders) walk(folder);
    return files;
}
function changes(before, after) {
    const said = [];
    for (const [path, stamp] of after) if (before.get(path) !== stamp) said.push(`${before.has(path) ? "written" : "made"}: ${path}`);
    for (const path of before.keys()) if (!after.has(path)) said.push(`gone: ${path}`);
    return said;
}
const forget = () => { for (const name of readdirSync(events)) rmSync(join(events, name), { force: true }); };
const nothing = /^purr: nothing changed since the last build: the game for Unity in .* is up to date$/m;
const built = /^purr: built the game for Unity in /m;

try {
    const version = await run(["--version"]);
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec(version.said)[1]);

    const out = join(project, "Library", "Purr");
    const once = (...more) => run(["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", ...more]);
    const libraries = () => readdirSync(out).filter(name => /^game-\d+\./.test(name)).sort();
    // A build is made, and the one after finds nothing changed: also where the first wrote the project's components.json,
    // by which it had read the prefabs and scenes itself (build.c, components_stand)
    async function settle(what) {
        const first = await once();
        assert.equal(first.code, 0, `${what}:\n${first.said}`);
        assert.match(first.said, built, `${what}: it builds\n${first.said}`);
        assert.doesNotMatch(first.said, nothing, what);
        await settled(what);
        return first;
    }
    async function settled(what) {
        forget();
        const before = snapshot(project);
        const again = await once();
        assert.equal(again.code, 0, again.said);
        assert.match(again.said, nothing, `${what}: a build with nothing changed since the last still builds:\n${again.said}`);
        assert.doesNotMatch(again.said, /compiling|linking|built the game/, `${what}: the build after says nothing else\n${again.said}`);
        assert.deepEqual(changes(before, snapshot(project)), [], `${what}: ...and writes nothing, in its folder or the project`);
        assert.deepEqual(readdirSync(events), [], `${what}: ...and compiles nothing`);
    }

    // As a plugin runs it: how far it is, which is a step in the JSON and nothing in the text
    const editor = await once("--messages", "json");
    assert.equal(editor.code, 0, editor.said);
    const heard = editor.said.split("\n").filter(line => line.trim()).map(line => JSON.parse(line));
    const progress = new Set(heard.filter(event => event.event === "progress").map(event => event.step));
    for (const step of ["reading Unity metadata", "reading Unity scenes and prefabs", "reading Unity prefabs", "compiling Purr code and assets"]) {
        assert(progress.has(step), `${step} is among ${[...progress].join(", ")}`);
    }
    assert(heard.some(event => event.event === "message" && /^built the game for Unity in /.test(event.text)), editor.said);
    await settled("the first build of a project");
    // A follower's build is of the files in its private overlay: only names the project has, and none of the project's
    // own that isn't there. A replacement must be seen on every run, even though neither the local files nor the
    // ordinary build stamp changed.
    const scratch = join(project, "Library", "Play");
    const beforePlay = snapshot(assets, out, join(project, "Packages"));
    const shared = () => run(["unity", "Assets", "-o", "Library/Play", "--assets", "Assets"]);
    const replacement = join(scratch, "inputs", "Assets", "Game.purr");
    put(replacement, game + "\ncomponent Broken { Missing m; }\n");
    put(join(scratch, "inputs", "Assets", "NotLocal.purr"), "this should never be compiled");
    for (const name of readdirSync(join(out, "csharp")).filter(n => n.endsWith(".purr")))
        put(join(scratch, "inputs", "Library", "Purr", "csharp", name), readFileSync(join(out, "csharp", name)));
    env.PURR_PLAY_INPUTS = "1";
    const invalid = await shared();
    assert.notEqual(invalid.code, 0, invalid.said);
    assert.match(invalid.said, /Missing/);
    put(replacement, game);
    const absent = join(assets, "NotInMatch.purr");
    put(absent, "component Broken { Missing m; }\n");
    const valid = await shared();
    rmSync(absent);
    assert.equal(valid.code, 0, valid.said);
    assert(!existsSync(join(scratch, "built")));
    assert.deepEqual(changes(beforePlay, snapshot(assets, out, join(project, "Packages"))), []);
    delete env.PURR_PLAY_INPUTS;
    assert.match((await once()).said, nothing);
    // Asked to check what it keeps, purr doesn't take the last build's word for the whole project
    env.PURR_KEPT_CHECK = "1";
    const checked = await once();
    delete env.PURR_KEPT_CHECK;
    assert.equal(checked.code, 0, checked.said);
    assert.match(checked.said, built, `PURR_KEPT_CHECK reads the project again:\n${checked.said}`);
    assert.match((await once()).said, nothing);
    assert.equal(libraries().length, 1, `one library is left: ${libraries()}`);
    const by = readFileSync(join(out, "made-by"), "utf8");
    const packageOf = () => readFileSync(join(out, "package.stamp"), "utf8").split(" ")[0];
    assert.match(by, /^\S+ \([0-9a-f]{16}\)$/, "made-by says which purr built the game");
    assert(readFileSync(join(out, "gen", "library.c"), "utf8").includes(`return "${by}";`), "...as the game's library says it of itself");
    assert.equal(readFileSync(join(out, "game-hash"), "utf8").length, 16);
    // The build's schema says the game's hash and its types'; the one the project's C# was written from says the types'
    // alone (build.c, write_unity_package)
    const keptSchema = readFileSync(join(out, "package", "schema.json"), "utf8");
    assert.match(readFileSync(join(out, "schema.json"), "utf8"), /^\{"abi":2,"hash":"[0-9A-F]{16}","typesHash":"[0-9A-F]{16}",/);
    assert.match(keptSchema, /^\{"abi":2,"typesHash":"[0-9A-F]{16}","game":"\w+","tickRate":\d+,"types":/, "the C#'s schema has no hash of the game's own, nor how it numbers its assets");
    // The map says which numbers it goes by, as the build's schema does, so a match that runs another build isn't shown by it
    assert.equal(JSON.parse(readFileSync(join(out, "unity.json"), "utf8")).numbers, "00000000000000AB");
    JSON.parse(keptSchema);
    // The schedule is beside the build, as purr schedule says it of the same project: Unity's windows and its hints
    // read it. The build's own compile writes it (build.c, keep_schedule): no other purr is asked, so nothing of an
    // answer is ever beside it
    const schedule = join(out, "schedule.json");
    const asked = async () => {
        const said = await run(["schedule", "Assets", "--assets", "Assets", "--json"]);
        assert.equal(said.code, 0, said.said);
        return said.said.replaceAll("\r\n", "\n");
    };
    const written = () => readFileSync(schedule, "utf8").replaceAll("\r\n", "\n");
    const text = () => JSON.parse(written()).lines.map(line => line.spans.map(span => span.text).join("")).join("\n");
    assert.equal(written(), await asked(), "schedule.json is what purr schedule --json prints");
    assert.match(text(), /Health/, "...and names the game's own");
    assert(!existsSync(schedule + ".new"), "no other purr was asked for it, into a file of its own");

    // What the game's code does with each local field is beside the build too (build.c, write_unity_local_uses):
    // the package's post-processor reads it for the `[Local]` fields of the game's C# classes. Here no code names one
    const uses = join(out, "local-uses.json");
    assert.deepEqual(JSON.parse(readFileSync(uses, "utf8")), { localFields: [] }, "local-uses.json, of a game that uses no local field");

    // ...and what the editor's hint says of each object of each prefab and scene the bake read (unity_hints.inc,
    // build.c): the package reads it once a build. The editor's alone: a player's build has none (below)
    const objects = join(out, "objects.json");
    const record = JSON.parse(readFileSync(objects, "utf8"));
    assert.equal(record.version, 1);
    const enemy = record.assets.find(asset => asset.path.replaceAll("\\", "/").endsWith("Enemy.prefab"));
    assert(enemy && /^[0-9a-f]{32}$/.test(enemy.guid) && enemy.scene === false, `objects.json names Enemy.prefab by its guid: ${JSON.stringify(record.assets.map(asset => asset.path))}`);
    assert(record.assets.some(asset => asset.scene), "...and the scenes");
    // What it says of a kind of component is asked of the same purr, which reads no project and writes nothing
    const kinds = await run(["unity", "--kinds"], "PurrRigidbody\nRigidbody\n  MeshRenderer \n\nNavMeshAgent\n");
    assert.equal(kinds.code, 0, kinds.said);
    assert.deepEqual(JSON.parse(kinds.said).kinds.map(kind => [kind.type, kind.word]),
        [["PurrRigidbody", "simulated"], ["Rigidbody", "unity"], ["MeshRenderer", "unity"], ["NavMeshAgent", "left"]], kinds.said);

    // Each thing a build is made of builds it again, once
    const prefab = join(assets, "Enemy.prefab");
    const source = join(assets, "More", "Logic", process.platform === "win32" ? "New.PURR" : "New.purr");
    const tweaks = join(assets, "More", "Logic", "new.tweaks");
    const baked = join(out, "prefabs", "Assets", "Enemy.prefab.tprefab");
    const stalePrefab = join(out, "prefabs", "Assets", "Gone.prefab.tprefab");
    put(stalePrefab, "no longer in the project\n");
    const fixed = new Date("2020-01-01T12:00:00Z");
    utimesSync(baked, fixed, fixed);
    const steps = [
        ["a new nested source", () => {
            put(join(assets, "Samples~", "Broken.purr"), "this should never be compiled");
            put(join(assets, ".hidden", "Broken.purr"), "this should never be compiled");
            put(source, "component FromNewFolder { int count; }\n");
        }],
        ["a nested tweaks file appeared", () => put(tweaks, "// Nothing set\n")],
        ["a nested tweaks file went", () => rmSync(tweaks)],
        ["the nested source went", () => rmSync(source)],
        ["a prefab changed", () => put(prefab, readFileSync(prefab, "utf8") + "\n")],
        ["a prefab changed, of the same size and with its old time put back", () => {
            const [text, time] = [readFileSync(prefab, "utf8"), statSync(prefab).mtime];
            const other = text.replace(/(m_LocalPosition: \{x: )\d/, (_, at) => at + "7");
            assert(other !== text && other.length === text.length);
            writeFileSync(prefab, other);
            utimesSync(prefab, time, time);
            assert.equal(statSync(prefab).mtimeMs, time.getTime());
        }],
        ["the game's code changed", () => put(join(assets, "Game.purr"), readFileSync(join(assets, "Game.purr"), "utf8") + "\nsingleton Added { int n; }\nsystem Count(mut Added a)\n{\n    a.n += 1;\n}\n")],
        ["a file an asset names changed", () => put(join(assets, "rules.txt"), "two, and longer\n")],
        ["what Unity's compile lowered of the game's C# changed", () => {
            const lowered = join(project, "Library", "Purr", "csharp", "Assembly-CSharp.identities.json");
            put(lowered, readFileSync(lowered, "utf8") + "\n");
        }],
        ["an output went", () => rmSync(join(out, "unity.json"))],
        ["what purrc said of the schedule went", () => rmSync(join(out, "gen", "schedule.marks"))],
        ["what the code does with local fields went", () => rmSync(uses)],
        ["the editor's record of each object went", () => rmSync(objects)],
        ["the newest library went", () => rmSync(join(out, libraries().at(-1)))],
        ["the host library went", () => rmSync(join(out, embedLibrary))],
        ["the C# written of the game into the project went", () => rmSync(join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGame.cs"))],
        ["what purr keeps of that C# went", () => rmSync(join(out, "package"), { recursive: true })],
        ["the installation changed", () => put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\nnew\n")],
    ];
    for (const [what, change] of steps) {
        const packageBy = packageOf();
        change();
        await settle(what);
        // What stands for the game's C# untouched (the first word of package.stamp) is of the purr that wrote it:
        // another may write it otherwise of the same game
        if (what === "the installation changed") assert.notEqual(packageOf(), packageBy, "another purr writes the C# again");
        if (what === "a new nested source") {
            assert.equal(statSync(baked).mtimeMs, fixed.getTime(), "a code edit leaves unchanged prefab text alone");
            assert(!existsSync(stalePrefab), "a removed prefab leaves no diagnostic source");
        }
        if (what === "a new nested source" || what === "the nested source went") {
            assert.equal(readFileSync(join(out, "gen", "game.h"), "utf8").includes("FromNewFolder"), existsSync(source), what);
        }
        assert.equal(libraries().length, 1, `${what}: the libraries before the newest are gone: ${libraries()}`);
    }
    assert.notEqual(readFileSync(join(out, "made-by"), "utf8"), by, "another installation is another purr, and made-by says it");
    assert.match(text(), /^stage \d+ +Count\b[\s\S]*writes Added/m, "the schedule follows the game");
    assert.equal(written(), await asked());

    // Unity's compile writes a map beside the Purr it lowers. A line added above a method
    // in C# changes that map and no Purr: nothing is built, and the schedule says the method's line as it is now, by a
    // map put back with its old time too. So with the hints beside it
    const lines = join(out, "csharp", "Assembly-CSharp.purr.map"), hints = join(out, "csharp", "Assembly-CSharp.purr.hints");
    const enemy_ = join(assets, "Enemy.cs").replaceAll("\\", "/");
    const mapped = line => `host\tunity\n34\t${enemy_}\t${line}\t9\nname\tGame.Enemy_Chase\tGame.Enemy.Chase\t${enemy_}\t${line}\t14\n`;
    const chase = () => JSON.parse(written()).systems.find(system => system.purr === "Game.Enemy_Chase");
    const unmapped = chase();
    assert.equal(unmapped.name, "Game.Enemy_Chase", "with no map a method is named as its Purr is");
    const old = new Date("2020-06-01T12:00:00Z");
    for (const line of [12, 20]) {
        put(lines, mapped(line));
        utimesSync(lines, old, old);
        put(hints, `says\tPCS0906\t${enemy_}\t${line + 1}\t13\tGame.Enemy_Chase\t\tIt changes another entity.\n`);
        utimesSync(hints, old, old);
        forget();
        const libraryWas = libraries();
        const moved = await once();
        assert.match(moved.said, nothing, `a map alone changed:\n${moved.said}`);
        assert.deepEqual([libraries(), readdirSync(events)], [libraryWas, []], "...and builds nothing");
        const now = chase();
        assert.deepEqual([now.name, now.file, now.line, now.column], ["Game.Enemy.Chase", enemy_, line, 14], "the schedule has the method at its line");
        const said = JSON.parse(written());
        assert.equal([...said.hints, ...said.mistakes].find(hint => hint.id === "PCS0906")?.line, line + 1, "...and the hint at its own");
        assert.match(text(), /^stage \d+ +Game\.Enemy\.Chase\b/m);
        assert.equal(written(), await asked(), "...as purr schedule says it");
    }
    rmSync(schedule);
    assert.match((await once()).said, nothing);
    assert.equal(chase().line, 20, "a schedule that went is there again, with nothing built");
    rmSync(lines);
    rmSync(hints);
    assert.match((await once()).said, nothing);
    assert.deepEqual(chase(), unmapped);

    // An object of a scene given another component is another game of the same types. The game's own hash, which
    // its view packets say, is another; game-hash, the hash of its types alone, which the project's C# says too
    // (unity_code.c: PurrGameSchema.Hash), is as it was. So Unity compiles nothing again for it (build.c, game_types_in)
    const gameHash = () => {
        for (const name of ["game.c", "game_plumbing.c"]) {
            const file = join(out, "gen", name);
            const found = existsSync(file) && /\n    \.hash = 0x([0-9A-F]{16})ull/.exec(readFileSync(file, "utf8"));
            if (found) return found[1];
        }
        assert.fail("the game's C says no hash");
    };
    const typesHash = () => readFileSync(join(out, "game-hash"), "utf8");
    const level = join(assets, "Level.unity");
    const [gameBefore, typesBefore] = [gameHash(), typesHash()];
    const pair = ["--- !u!114 &1875033674", "MonoBehaviour:", "  m_ObjectHideFlags: 0", "  m_CorrespondingSourceObject: {fileID: 0}",
        "  m_PrefabInstance: {fileID: 0}", "  m_PrefabAsset: {fileID: 0}", "  m_GameObject: {fileID: 1875033671}", "  m_Enabled: 1",
        "  m_EditorHideFlags: 0", "  m_Script: {fileID: 11500000, guid: c0000000000000000000000000000005, type: 3}", "  m_Name: ",
        "  m_EditorClassIdentifier: Assembly-CSharp::Pair", "  left: 3", ""].join("\n");
    const withPair = readFileSync(level, "utf8")
        .replace(/(  - component: \{fileID: 1875033672\}\r?\n)/, "$1  - component: {fileID: 1875033674}\n")
        .replace("--- !u!1660057539 ", pair + "--- !u!1660057539 ");
    assert(withPair.includes("  - component: {fileID: 1875033674}\n") && withPair.includes(pair), "the scene's Base, a Health alone, got a Pair");
    put(level, withPair);
    await settle("an object of a scene got another component");
    assert.notEqual(gameHash(), gameBefore, "an object with components no entity had together is another game");
    assert.equal(typesHash(), typesBefore, "...of the same types: game-hash is as it was");
    put(join(assets, "Game.purr"), readFileSync(join(assets, "Game.purr"), "utf8") + "\ncomponent Weight { float kilos; }\n");
    // The build after one that changed the types reads them again and comes to the same game: the library stands, so
    // a match that plays takes nothing in twice
    assert.match((await once()).said, built);
    const published = snapshot(out);
    const same = await once();
    assert.equal(same.code, 0, same.said);
    const isLibrary = /[\\/](game|pack)-\d+\b[^\\/]*$/;
    assert.deepEqual(changes(published, snapshot(out)).filter(line => isLibrary.test(line)), [], `the same game is published once:\n${same.said}`);
    await settled("the game got another component type");
    assert.notEqual(typesHash(), typesBefore, "a type the game didn't have is other types: game-hash is another");

    // local-uses.json follows the game's code, names the file whose code uses a field, and is written only where
    // it says something else: the package tells a build that changed it by the file's time
    const usesTime = () => statSync(uses, { bigint: true }).mtimeNs;
    const unused = usesTime();
    put(join(assets, "Game.purr"), readFileSync(join(assets, "Game.purr"), "utf8") + `
singleton Lit { int on; local int shown; local int idle; }
local singleton Seen { int n; }
view Show(Lit lit, mut Seen seen)
{
    seen.n += lit.shown;
}
`);
    await settle("a view that reads a local field was added");
    const said = JSON.parse(readFileSync(uses, "utf8")).localFields;
    assert.equal(said.length, 1, `one local field is used: ${JSON.stringify(said)}`);
    assert.deepEqual([said[0].of, said[0].field, said[0].writes], ["Lit", "shown", []]);
    assert.equal(said[0].reads.length, 1);
    assert.match(said[0].reads[0].replaceAll("\\", "/"), /(^|\/)Assets\/Game\.purr$/, "...by the game's own file, as purr was given it");
    assert.notEqual(usesTime(), unused, "the build that changed what is used wrote the file");
    const used = usesTime();
    const embedLib = join(out, embedLibrary);
    const unityMap = join(out, "unity.json");
    const embedBefore = statSync(embedLib, { bigint: true }).mtimeNs;
    const mapBefore = statSync(unityMap, { bigint: true }).mtimeNs;
    put(join(assets, "Game.purr"), readFileSync(join(assets, "Game.purr"), "utf8") + `
system Glow(mut Lit lit)
{
    lit.on += 1;
}
`);
    await settle("code that uses no local field was added");
    assert.equal(usesTime(), used, "a build that changed nothing of what is used leaves the file as it was");
    assert.equal(statSync(embedLib, { bigint: true }).mtimeNs, embedBefore, "a game-only edit leaves purr_embed as it was");
    assert.equal(statSync(unityMap, { bigint: true }).mtimeNs, mapBefore, "a game-only edit leaves unity.json as it was");

    // The text is of the game the build is of. A `dev` declaration is in neither: the editor's build isn't a dev
    // build, and purr schedule of a Unity project says the game purr unity builds of it (with --dev, the one
    // purr unity --dev builds), so nothing is in the schedule that the editor doesn't run
    put(join(assets, "Game.purr"), readFileSync(join(assets, "Game.purr"), "utf8") + "\ndev command(int by) Cheat(mut Added a, PlayerID sender)\n{\n    a.n += by;\n}\n");
    await settle("a dev command was added");
    assert.doesNotMatch(text(), /Cheat|PurrSetField/, "what only a dev build has is not in the schedule of a build that is none");
    assert.equal(written(), await asked(), "...nor in what purr schedule says of the project");
    const dev = await run(["schedule", "Assets", "--assets", "Assets", "--dev"]);
    assert.equal(dev.code, 0, dev.said);
    assert.match(dev.said, /Cheat: Cheat/, `with --dev it is the dev build's:\n${dev.said}`);

    // A player's game is built into a folder of its own, with a record of its own, and writes none of the project's C#
    const player = join(project, "Library", "PurrPlayer", "windows");
    const release = () => run(["unity", "Assets", "-o", "Library/PurrPlayer/windows", "--assets", "Assets", "--release"]);
    const before = snapshot(join(project, "Packages"), out);
    const first = await release();
    assert.equal(first.code, 0, first.said);
    assert.match(first.said, built);
    forget();
    const inPlayer = snapshot(player);
    const again = await release();
    assert.match(again.said, nothing, `a player's build with nothing changed:\n${again.said}`);
    assert.deepEqual(changes(inPlayer, snapshot(player)), []);
    assert.deepEqual(readdirSync(events), []);
    assert.deepEqual(changes(before, snapshot(join(project, "Packages"), out)), [], "the editor's build and the project's C# are left alone by it");
    assert(existsSync(join(player, "made-by")) && existsSync(join(player, "game-hash")));
    assert(!existsSync(join(player, "schedule.json")), "a player's game has no schedule: nothing shows it");
    assert(!existsSync(join(player, "local-uses.json")), "...and says nothing of local fields: the editor's game does");
    assert(!existsSync(join(player, "objects.json")), "...nor of the project's objects: only the editor's hint reads that");
    const unchanged = await once();
    assert.match(unchanged.said, nothing, `...and the editor's build still finds nothing changed:\n${unchanged.said}`);

    // The registration record is from the exact program that went into the player, with the
    // effective capacity (including an omitted setting). The Editor build need not register.
    const metadata = join(player, "player.simulation");
    assert(!existsSync(join(out, "player.simulation")));
    const identity = players => {
        const [id, capacity, tool] = readFileSync(metadata, "utf8").split("\n");
        assert.match(id, /^[a-f0-9]{64}$/);
        assert.equal(capacity, String(players));
        assert.equal(tool, readFileSync(join(player, "made-by"), "utf8"));
        assert(readFileSync(join(player, "gen", "game_identity.c"), "utf8").includes(`#define PURR_SIMULATION_ID "${id}"`));
        assert(readFileSync(join(player, "gen", "game.h"), "utf8").includes(`#define PURR_GAME_PLAYERS ${capacity}u`));
        return id;
    };
    const defaultId = identity(16);
    if (process.platform === "win32") {
        // Even a matching simulation cannot use the single-library replay
        // format when its game needs the rules asset. No fallback to a
        // staged player, broad upload or changes to the regular build.
        const replay = join(project, "Library", "Private");
        env.PURR_CONSENSUS_PLAYER = defaultId;
        const denied = await run(["unity", "Assets", "-o", replay, "--assets", "Assets", "--distribution"]);
        delete env.PURR_CONSENSUS_PLAYER;
        assert.equal(denied.code, 1, denied.said);
        assert.match(denied.said, /private replay requires/);
        assert(!existsSync(join(replay, "replay.dll")));
        assert(!existsSync(join(replay, "player.simulation")));
        assert.deepEqual(changes(inPlayer, snapshot(player)), []);
    }
    rmSync(metadata);
    assert.match((await release()).said, built);
    assert.equal(identity(16), defaultId, "an otherwise cached player rebuilds missing registration metadata");
    const seats = join(assets, "Seats.purr");
    put(seats, "settings { maxPlayers = 4; }\n");
    const changed = await release();
    assert.equal(changed.code, 0, changed.said);
    assert.notEqual(identity(4), defaultId);
    rmSync(seats);

    // A build that warns says so each time, notes and all, though the ones after the first build nothing
    put(join(assets, "beside.c"), "int beside(void) { return 1; }\n");
    const warning = /[^\n]*beside\.c:1:1: warning: purr doesn't build this[^\n]*\n  = note: [^\n]*/g;
    const warned = await once();
    assert.equal(warned.code, 0, warned.said);
    assert.match(warned.said, built);
    assert.equal(warned.said.match(warning)?.length, 1, warned.said);
    const beforeReplay = snapshot(project);
    for (let i = 0; i < 2; i++) {
        const replay = await once();
        assert.match(replay.said, nothing);
        assert.deepEqual(replay.said.match(warning), warned.said.match(warning));
        assert.doesNotMatch(replay.said, /compiling|linking|built the game/);
        assert.deepEqual(changes(beforeReplay, snapshot(project)), []);
    }
    const warningRecord = join(out, "built");
    writeFileSync(warningRecord, readFileSync(warningRecord).subarray(0, -6));
    const repaired = await once();
    assert.match(repaired.said, built, "a truncated record has to rebuild");
    assert.deepEqual(repaired.said.match(warning), warned.said.match(warning));
    rmSync(join(assets, "beside.c"));
    const removed = await once();
    assert.match(removed.said, built);
    assert.doesNotMatch(removed.said, /beside\.c/);
    await settled("the warning's cause went");

    // The log Unity's editor has purr write into, which outlives the editor's own hold of the build: its text and, at
    // its end, the exit code beside it
    const log = join(root, "editor.log");
    env.PURR_BUILD_LOG = log;
    assert.equal((await once()).code, 0);
    delete env.PURR_BUILD_LOG;
    assert.match(readFileSync(log, "utf8"), nothing);
    assert.equal(readFileSync(log + ".done", "utf8").trim(), "0");

    // A build that fails leaves no record either, and the next good one builds
    const good = readFileSync(join(assets, "Game.purr"), "utf8");
    put(join(assets, "Game.purr"), good + "\ncomponent Broken { Missing m; }\n");
    const failed = await once();
    assert.notEqual(failed.code, 0, failed.said);
    assert(!existsSync(join(out, "built")), "a failed build leaves no record");
    assert(!existsSync(schedule), "...and no schedule of the game before it");
    const errors = failed.said.split("\n").filter(line => line.includes(": error"));
    assert(errors.length > 0 && new Set(errors).size === errors.length,
        `the error is said once, by the build, and not again by what it asked for the schedule:\n${failed.said}`);
    put(join(assets, "Game.purr"), good);
    await settle("the error was fixed");

    // A helper rename invalidates the last C# lowering. Recovery still publishes the new
    // helper and its siblings to the IDE so the programmer can fix the call.
    const combat = join(assets, "Combat.purr");
    const lowered = join(out, "csharp", "Assembly-CSharp.purr");
    const caller = readFileSync(lowered, "utf8");
    const apiPath = join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGameData.cs");
    const api = () => readFileSync(apiPath, "utf8");
    const beforeShared = api();
    put(combat, "namespace Combat; struct Stats { int Stats }");
    const invalidField = await once();
    assert.notEqual(invalidField.code, 0, invalidField.said);
    const invalidRecovery = await run(["unity", "Assets", "-o", "Library/Purr/declared", "--assets", "Assets", "--declarations"]);
    assert.notEqual(invalidRecovery.code, 0, invalidRecovery.said);
    assert.equal(api(), beforeShared, "component recovery must not generate from a library that isn't right");
    put(combat, "namespace Combat; int Damage() { return 1; } int Heal() { return 2; }");
    put(lowered, caller + "\nsystem Apply(mut Health h) { h.hp -= Combat.Damage(); }\n");
    await settle("a helper called from C#");
    assert.match(api(), /public static int Damage\(/);
    put(combat, "namespace Combat; int Hit() { return 1; } int Heal() { return 2; }");
    const beforeRename = api();
    let reader = openSync(apiPath, "r"), oldContents;
    // Windows can block replacement until the editor finishes reading. Release the handle
    // when the new file is staged, well within the writer's retry window.
    const releaseReader = process.platform === "win32" && setInterval(() => {
        if (!readdirSync(dirname(apiPath)).some(name => /^PurrGameData\.cs\.\d+~$/.test(name))) return;
        clearInterval(releaseReader);
        oldContents = readFileSync(reader, "utf8");
        closeSync(reader);
        reader = undefined;
    }, 10);
    try {
        const renamed = await once();
        assert.notEqual(renamed.code, 0, renamed.said);
        assert.match(renamed.said, /Damage/);
        assert.equal(oldContents ?? readFileSync(reader, "utf8"), beforeRename, "an open reader still sees the complete previous file");
    } finally {
        if (releaseReader) clearInterval(releaseReader);
        if (reader !== undefined) closeSync(reader);
    }
    assert(existsSync(join(out, "declared", "gen")), "a build that failed builds the declarations");
    assert(!readdirSync(join(out, "declared")).some(name => /^bake.*\.kept$/.test(name)), "...from the bake it made, not another");
    assert.match(api(), /public static int Hit\(/);
    assert.match(api(), /public static int Heal\(/);
    assert.doesNotMatch(api(), /public static int Damage\(/);

    // An error in the library itself must not replace the checked API with a partial one.
    const previousShared = api();
    put(combat, "namespace Combat; int Hit() { return Missing(); } int Heal() { return 2; }");
    const brokenLibrary = await once();
    assert.notEqual(brokenLibrary.code, 0, brokenLibrary.said);
    assert.match(brokenLibrary.said, /Missing/);
    assert.equal(api(), previousShared, "the last good signatures survive a broken helper");
    put(combat, "namespace Combat; int Damage() { return 7; } int Heal() { return 2; }");
    await settle("fix the shared library and the stale call");
    assert.match(api(), /public static int Damage\(/);
    assert.doesNotMatch(api(), /public static int Hit\(/);

    // Unity's editor, which may be loading its scripts, is asked before their folder is written (build.c, ask_to_write):
    // with nothing to write purr doesn't ask, and what there is waits for the answer
    const asks = join(root, "asks");
    env.PURR_ASKS_TO_WRITE = asks;
    assert.match((await once()).said, nothing, "a build with nothing to write doesn't wait for the editor");
    const packages = join(project, "Packages"), unasked = snapshot(packages);
    put(combat, "namespace Combat; int Damage() { return 7; } int Heal() { return 2; } int Late() { return 3; }");
    let ended = false;
    const waiting = once().finally(() => ended = true);
    while (!existsSync(asks) && !ended) await new Promise(accept => setTimeout(accept, 10));
    assert(!ended, `purr asks before it writes: ${ended && (await waiting).said}`);
    await new Promise(accept => setTimeout(accept, 300));
    assert.deepEqual(changes(unasked, snapshot(packages)), [], "nothing of the folder is written until the editor answers");
    rmSync(asks);
    const answered = await waiting;
    delete env.PURR_ASKS_TO_WRITE;
    assert.equal(answered.code, 0, answered.said);
    assert.match(api(), /public static int Late\(/, "...and all of it once it has");
    assert(!existsSync(asks));

    // Simulation-only declarations are legal, and the C# that uses one is told why it can't, at that line.
    put(combat, "namespace Combat; int Damage() { return 7; } struct Stats { int[2][3] cells; } T Id<T>(T a) { return a; }");
    const omitted = await once();
    assert.equal(omitted.code, 0, omitted.said);
    assert.doesNotMatch(omitted.said, /warning|C# can't/, "the build has nothing to say of them");
    assert.match(api(), /Obsolete\("Combat\.Stats: C# can't have the field 'cells', an int\[2\]\[3\]\. [^"]+", true\)\] public object cells/);
    assert.match(api(), /Obsolete\("Combat\.Id: C# can't have a generic one\. Share one of the type you need\.", true\)\] public static object Id\(/);
    assert.match(api(), /public static int Damage\(/);
    rmSync(combat);
    put(lowered, caller);
    await settle("remove the shared library and its caller");
    assert.doesNotMatch(api(), /namespace PurrNet\.Cheetah\.Game\.Combat/);

    // A project whose game declares no scene Main, as one made of simulated classes alone doesn't, starts in one purr
    // declares (build.c, UNITY_MAIN_PATH): the build writes it beside Unity.purr, and takes it away once the game
    // declares its own. The words in a comment or in text declare nothing.
    const declared = join(out, "Main.purr");
    assert(good.startsWith("scene Main { }\n"), "the fixture's game declares Main");
    assert(!existsSync(declared), "a game with a scene Main of its own gets none of purr's");
    put(join(assets, "Game.purr"), "// no scene Main { } here\nconst string said = \"scene Main\";\n" + good.slice("scene Main { }\n".length));
    await settle("the game declares no scene Main");
    assert.match(readFileSync(declared, "utf8"), /^scene Main \{ \}$/m, "purr declares the scene the match starts in");
    const scheduled = await run(["schedule", "Assets", "--assets", "Assets"]);
    assert.equal(scheduled.code, 0, `purr schedule reads the project as purr unity does:\n${scheduled.said}`);
    // A Unity scene named Main (a new project's first scene, often) is no scene Main of the game's, of which a game
    // has one: purr declares it in its own source as UnityEngine.Scenes.Scenes.Main_, and still declares the one the
    // match starts in. Adding a Unity scene leaves game-hash (typesHash) and PurrGame.cs untouched so Unity never
    // reloads the domain for scene edits.
    const typesBeforeScene = typesHash();
    const purrGameBefore = statSync(join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGame.cs"), { bigint: true }).mtimeNs;
    const purrGameDataBefore = statSync(join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGameData.cs"), { bigint: true }).mtimeNs;
    put(join(assets, "Scenes", "Main.unity"), readFileSync(join(assets, "Level.unity"), "utf8"));
    put(join(assets, "Scenes", "Main.unity.meta"), readFileSync(join(assets, "Level.unity.meta"), "utf8").replace(/guid: \w+/, "guid: a00000000000000000000000000000ee"));
    await settle("a Unity scene is named Main");
    assert.match(readFileSync(join(out, "Unity.purr"), "utf8"), /^ *\[SceneNumber\(\d+, "a0+ee", "[^"]*Scenes\/Main\.unity"\)\] scene Main_ \{ \} \/\/ Main\.unity$/m, "the Unity scene is declared by a name that isn't the start's");
    assert.match(readFileSync(declared, "utf8"), /^scene Main \{ \}$/m, "...and purr still declares the scene the match starts in");
    assert.equal(typesHash(), typesBeforeScene, "adding a Unity scene leaves game-hash (typesHash) unchanged");
    assert.equal(statSync(join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGame.cs"), { bigint: true }).mtimeNs, purrGameBefore, "...and leaves PurrGame.cs untouched");
    assert.equal(statSync(join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGameData.cs"), { bigint: true }).mtimeNs, purrGameDataBefore, "...and leaves PurrGameData.cs untouched");
    rmSync(join(assets, "Scenes"), { recursive: true });
    await settle("the Unity scene named Main went");
    // What the scenes, the prefabs and the exported meshes hold changes no type of the game's, so Unity compiles no C#
    // again for it: with a Prefab in the game's state (an enum of every prefab and scene), one prefab
    // more, and at last no scene and no prefab at all, where no object has a Transform
    const named = readFileSync(join(assets, "Game.purr"), "utf8");
    put(join(assets, "Game.purr"), named + "\nsingleton Wave { Prefab next; }\nsystem Next(mut Wave w)\n{\n    w.next = default;\n}\n");
    await settle("the game holds a prefab's name");
    const typesOfContent = typesHash();
    const sameTypes = async (what, build = settle) => {
        await build(what);
        assert.equal(typesHash(), typesOfContent, `${what}: game-hash is as it was`);
        assert.equal(statSync(join(project, "Packages", "dev.purrnet.cheetah.generated", "PurrGame.cs"), { bigint: true }).mtimeNs, purrGameBefore, `${what}: PurrGame.cs is left alone`);
    };
    const content = ["Decor.prefab", "Enemy.prefab", "Game/Enemy.prefab", "Older/Unit.prefab", "Renamed.prefab", "Sub/Guard.prefab", "Sub/Health.prefab", "Unit.prefab",
        "Level.unity", "Renames.unity"].flatMap(name => [name, `${name}.meta`]);
    const kept = new Map(content.map(name => [name, readFileSync(join(assets, name), "utf8")]));
    put(join(assets, "Added.prefab"), kept.get("Unit.prefab"));
    put(join(assets, "Added.prefab.meta"), kept.get("Unit.prefab.meta").replace(/guid: \w+/, "guid: a00000000000000000000000000000ef"));
    await sameTypes("a prefab was added");
    assert.match(readFileSync(join(out, "gen", "game.h"), "utf8"), /purr_prefab_value_\d+_UnityEngine_Prefabs_Added/, "...which the game's C names");
    rmSync(join(assets, "Added.prefab"));
    rmSync(join(assets, "Added.prefab.meta"));
    for (const name of content) rmSync(join(assets, name));
    // (Its systems then run on no entity, which purr warns of)
    await sameTypes("every scene and prefab went", async what => {
        const bare = await once();
        assert.equal(bare.code, 0, `${what}:\n${bare.said}`);
    });
    for (const [name, text] of kept) put(join(assets, name), text);
    await sameTypes("the scenes and prefabs came back");
    put(join(assets, "Game.purr"), good.replace("scene Main { }\n", "namespace Start\n{\n    scene   Main { }\n}\n"));
    const own = await once();
    assert.equal(own.code, 0, `a game whose scene Main is in a namespace of its own builds:\n${own.said}`);
    assert(!existsSync(declared), "...and purr's own goes");
    // Godot builds the same native library from staged sources, without --assets.
    // The game's manifest lives at the project root and its relative paths start there.
    const godot = join(root, "Godot game"), staged = join(godot, ".godot", "purr", "src");
    const helper = join(godot, "combat", "rules.purr");
    put(join(godot, "purr.packages"), "./combat\n");
    put(join(godot, "combat", "purr.packages"), "package Combat\n");
    put(helper, "namespace Combat; int Hit() { return 1; }\n");
    put(join(staged, "game.purr"), "scene Main { }\nsingleton Health { int hp; }\nsystem Apply(mut Health h) { h.hp -= Combat.Hit(); }\n");
    const play = () => run(["unity", staged, "-o", dirname(staged), "--project-packages", godot]);
    const firstPlay = await play();
    assert.equal(firstPlay.code, 0, firstPlay.said);
    const samePlay = await play();
    assert.equal(samePlay.code, 0, samePlay.said);
    assert.match(samePlay.said, nothing);
    put(helper, "namespace Combat; int Tap() { return 1; }\n");
    const stale = await play();
    assert.notEqual(stale.code, 0, stale.said);
    assert.match(stale.said, /Hit/);
    console.log("ok: purr unity with nothing changed writes nothing and says so, and builds again for each thing a build is made of");
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
