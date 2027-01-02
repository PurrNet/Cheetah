// What an editor's build leaves of what it was made of (built_of.h), by the real purr: each source as the compile read it,
// whatever is saved meanwhile, and nothing where that isn't known. `purr edits` reads it (edits_test.mjs has the matches).
// And whose line each Debug.Log of a Unity project is, which a page is told (purr/debug.h).
// With the controlled compiler of build_overlap_test.mjs standing for clang, which can be held at a file, and
// unity_schema_library.c for the game's library.
// Usage: built_of_test.mjs <purr> <controlled compiler> <schema library> <Unity project> <a game's schema> <folder>
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";

const [purr, compiler, library, fixture, sample, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin"), tools = join(root, "tools", "bin");
for (const folder of [bin, tools]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
cpSync(purr, join(bin, `purr${suffix}`));
for (const name of ["clang", "wasm-ld"]) cpSync(compiler, join(tools, name + suffix));
for (const original of new Set([dirname(purr), dirname(compiler)]))
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) for (const to of [bin, tools]) cpSync(join(original, name), join(to, name));
function put(path, text) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
}
for (const [file, text] of Object.entries({
    "include/purr/run.h": "// fixture\n", "include/purr/embed.h": "// fixture\n", "src/engine/engine.c": "// engine source\n",
    "mingw/libclang_rt.builtins-x86_64.a": "fixture", "lib/native/libpurr_platform.a": "!<arch>\n", "lib/web/libpurr_platform.a": "!<arch>\n",
    "wasi/libclang_rt.builtins.a": "fixture", "web/shell.html": "<html><body>{{{ SCRIPT }}}</body></html>\n",
    "web/purr.js": "// page runtime\n", "web/purr.release.js": "// page runtime\n",
})) put(join(installation, file), text);
const schema = join(root, "given.json");
writeFileSync(schema, readFileSync(sample, "utf8").replaceAll('"Spinner"', '"Health"'));

/** A project, and purr run in it: one build at a time, and other projects' meanwhile. */
class Project {
    constructor(name, args) {
        Object.assign(this, { folder: join(root, name), events: join(root, `${name} events`), gate: join(root, `${name} gate`), args });
        for (const folder of [this.folder, this.events]) mkdirSync(folder, { recursive: true });
        this.out = join(this.folder, args[args.indexOf("-o") + 1]);
    }

    put(name, text) { put(join(this.folder, name), text); }

    run(more = [], env = {}, args = this.args) {
        const child = spawn(join(bin, `purr${suffix}`), [...args, ...more], {
            cwd: this.folder, windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: this.events,
                PURR_TEST_BUILD_LIBRARY: library, PURR_TEST_UNITY_SCHEMA: schema, LLVM_ROOT: dirname(tools),
                PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}`, ...env },
        });
        let said = "";
        for (const stream of [child.stdout, child.stderr]) stream.on("data", data => said += data);
        const late = setTimeout(() => child.kill(), 240000); // A limit for one that hangs
        return new Promise(done => child.on("close", code => { clearTimeout(late); done({ code, said }); }));
    }

    async builds(more) {
        const { code, said } = await this.run(more);
        assert.equal(code, 0, said);
        return said;
    }

    /** A build, and what's saved once the compile has read the game and its C is being compiled. */
    async buildsWhile(saves) {
        rmSync(this.gate, { force: true });
        rmSync(join(this.events, "game.c"), { force: true });
        const under_way = this.run([], { PURR_TEST_BUILD_GATE: this.gate, PURR_TEST_BUILD_GATE_SOURCE: "game.c" });
        let ended = false;
        under_way.then(() => { ended = true; });
        while (!existsSync(join(this.events, "game.c")) && !ended) await new Promise(done => setTimeout(done, 10));
        assert(!ended, `game.c is compiled:\n${ended && (await under_way).said}`);
        saves();
        writeFileSync(this.gate, "");
        const { code, said } = await under_way;
        assert.equal(code, 0, said);
    }

    /** The builds it knows, the newest first: null for one it doesn't. */
    get known() {
        const at = join(this.out, ".built-of"), builds = join(at, "builds");
        if (!existsSync(builds)) return [];
        return readFileSync(builds, "utf8").split("\n").slice(0, -1).map(line => {
            if (!line) return null;
            const [identity, key, layout, pack, library, assets] = line.split("\t"), name = join(at, identity.slice(0, 16));
            const files = unpack(readFileSync(`${name}.files`));
            const rest = existsSync(`${name}.rest`) ? readFileSync(`${name}.rest`, "utf8").split("\n").slice(0, -1).map(one => one.split("\t")) : [];
            for (const [is, file] of rest) files[file] = readFileSync(join(at, "rest", is), "utf8");
            const nodes = existsSync(`${name}.nodes`) ? readFileSync(`${name}.nodes`, "utf8") : null;
            return { identity, key, layout, pack, library, assets, files, nodes };
        });
    }

    /** What the project's files are now, by these names. */
    texts(names) { return Object.fromEntries(names.map(name => [name, readFileSync(join(this.folder, name), "utf8")])); }

    /** Every file of its output, by its size and time. */
    get stamps() {
        const all = {};
        const walk = folder => {
            for (const entry of readdirSync(folder, { withFileTypes: true })) {
                const path = join(folder, entry.name);
                if (entry.isDirectory()) walk(path);
                else all[path] = statSync(path, { bigint: true }).mtimeNs + ":" + statSync(path).size;
            }
        };
        walk(this.out);
        return all;
    }
}

/** What files.c packs (pack_files): names and their text. */
function unpack(bytes) {
    assert.equal(bytes.toString("latin1", 0, 16), "PURREDT1PURRPKLZ");
    const pieces = bytes.readUInt32LE(20), size = Number(bytes.readBigUInt64LE(24)), whole = Buffer.alloc(size);
    let from = 32 + 4 * pieces, to = 0;
    for (let i = 0; i < pieces; i++) {
        const has = bytes.readUInt32LE(32 + 4 * i), end = from + has, holds = Math.min(4 << 20, size - to);
        if (has === holds) { // As it is
            to += bytes.copy(whole, to, from, end);
            from = end;
            continue;
        }
        while (from < end) { // An LZ4 block
            const token = bytes[from++], more = n => {
                if (n === 15) for (let byte = 255; byte === 255;) n += byte = bytes[from++];
                return n;
            };
            const literal = more(token >> 4);
            to += bytes.copy(whole, to, from, from += literal);
            if (from >= end) break;
            const back = bytes.readUInt16LE(from);
            from += 2;
            for (let left = more(token & 15) + 4; left; left--, to++) whole[to] = whole[to - back];
        }
    }
    const files = {};
    const take = at => [at + 4 + whole.readUInt32LE(at), whole.toString("utf8", at + 4, at + 4 + whole.readUInt32LE(at))];
    for (let at = 0; at < size;) {
        const [name_end, name] = take(at), [end, text] = take(name_end);
        files[name] = text;
        at = end;
    }
    return files;
}

const GAME = "scene Main { }\ncomponent Health { int points; }\nevent(EarlySpawned) Setup(with Main)\n{\n    Spawn(Health { points = 1 });\n}\nsystem Heal(mut Health h)\n{\n    h.points += 1;\n}\n";
const more = n => `${GAME}singleton Added${n} { int n; }\nsystem Count${n}(mut Added${n} a)\n{\n    a.n += ${n};\n}\n`;

// Unity's game is Assets, and what its own compile lowered of the project's C#
async function unity() {
    const project = new Project("unity", ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--dev"]);
    cpSync(fixture, project.folder, { recursive: true });
    project.put("ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.0f1\n");
    project.put("Assets/More/New.purr", "component FromNew { int count; }\r\n// é\n"); // Its bytes, whatever ends its lines
    project.put("Assets/purr.packages", "# None\n");
    project.put("Assets/Samples~/Old.purr", "this isn't compiled\n");
    const names = ["Assets/Game.purr", "Assets/More/New.purr", "Assets/purr.packages",
        ...["Assembly-CSharp", "Refs", "Units"].map(name => `Library/Purr/csharp/${name}.purr`)].sort();
    await project.builds();
    const newest = () => {
        const [is] = project.known;
        assert(is, "it's known what the newest build was made of");
        assert.equal(is.identity, /PURR_SIMULATION_ID "(\w{64})"/.exec(readFileSync(join(project.out, "gen", "game_identity.c"), "utf8"))[1]);
        assert.equal(is.layout, JSON.parse(readFileSync(join(project.out, "schema.json"), "utf8")).hash);
        const numbered = start => readdirSync(project.out).filter(name => new RegExp(`^${start}-\\d+(\\.|$)`).test(name))
            .sort((a, b) => parseInt(b.slice(5)) - parseInt(a.slice(5)))[0] ?? "";
        assert.deepEqual([is.library, is.assets], [numbered("game"), numbered("pack")]);
        assert.deepEqual(Object.keys(is.files).sort(), names);
        return is;
    };
    await project.builds(); // The first writes what the prefabs are read by, so this builds too
    const first = newest();
    assert.deepEqual(first.files, project.texts(names));

    // Nothing changed, and nothing is written
    const before = project.stamps;
    assert.match(await project.builds(), /nothing changed since the last build/);
    assert.deepEqual(project.stamps, before);

    // Saved while it builds: it's of what was read, and the next is of what was saved
    const was = readFileSync(join(project.folder, "Assets/Game.purr"), "utf8");
    project.put("Assets/Game.purr", was + more(1).slice(GAME.length));
    const read = project.texts(names);
    await project.buildsWhile(() => {
        project.put("Assets/Game.purr", was + more(2).slice(GAME.length));
        project.put("Library/Purr/csharp/Units.purr", "// Lowered again\n" + read["Library/Purr/csharp/Units.purr"]);
    });
    assert.deepEqual(newest().files, read);
    const [second] = project.known;
    assert.deepEqual(project.known.map(b => b.identity).slice(0, 2), [second.identity, first.identity], "the one before is still known");
    await project.builds();
    assert.deepEqual(newest().files, project.texts(names));
    assert.notEqual(newest().identity, second.identity);

    // One with an error is no build
    const good = newest().identity;
    project.put("Assets/Game.purr", "component Broken { Missing m; }\n");
    assert.notEqual((await project.run()).code, 0);
    assert.equal(newest().identity, good);
    project.put("Assets/Game.purr", was);

    // Another player's edit is built of the files laid beside it
    const laid = join(project.folder, "Library", "Play", "inputs");
    for (const name of names) put(join(laid, name), read[name]);
    const said = await project.run([], { PURR_PLAY_INPUTS: "1" }, ["unity", "Assets", "-o", "Library/Play", "--assets", "Assets", "--dev"]);
    assert.equal(said.code, 0, said.said);
    const [play] = Object.assign(Object.create(Project.prototype), { out: join(project.folder, "Library", "Play") }).known;
    assert.deepEqual([play.identity, play.files], [second.identity, read]);

    // A record that went is made again, and a player's build has none
    rmSync(join(project.out, ".built-of"), { recursive: true });
    await project.builds();
    assert.deepEqual(newest().files, project.texts(names));
    const player = await project.run([], {}, ["unity", "Assets", "-o", "Player", "--assets", "Assets", "--release"]);
    assert.equal(player.code, 0, player.said);
    assert(!existsSync(join(project.folder, "Player", ".built-of")), "a player ships no source");
}

// A line of the game's is the game's whether its Purr is a file's, what Unity's compile lowered, or another player's laid
// beside it. One in Purr that comes with purr isn't
async function logs() {
    const project = new Project("logs", ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--dev"]);
    cpSync(fixture, project.folder, { recursive: true });
    project.put("ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.0.0f1\n");
    const says = {
        "Assets/Game.purr": '\nsystem SaysHere(mut Time.Scale speed)\n{\n    Debug.Log("of a file");\n    Time.SetScale(speed, 1, "Time.timeScale");\n}\n',
        "Library/Purr/csharp/Units.purr": '\nnamespace Says\n{\n    system SaysLowered() { Debug.Log("lowered"); }\n}\n',
        "Library/Purr/csharp/Assembly-CSharp.purr": "", "Library/Purr/csharp/Refs.purr": "",
    };
    for (const [name, code] of Object.entries(says)) {
        const text = readFileSync(join(project.folder, name), "utf8") + code;
        for (const at of [name, "Library/Play/inputs/" + name]) project.put(at, text);
    }
    for (const [out, more, env] of [["Library/Purr", ["--dev"]], ["Library/Play", ["--dev"], { PURR_PLAY_INPUTS: "1" }], ["Player", ["--release", "--distribution"]]]) {
        const { code, said } = await project.run(more, env, ["unity", "Assets", "-o", out, "--assets", "Assets"]);
        assert.equal(code, 0, said);
        const gen = join(project.folder, out, "gen"), calls = {};
        for (const file of readdirSync(gen).filter(name => name.endsWith(".c")))
            for (const [, call, text] of readFileSync(join(gen, file), "utf8").matchAll(/(purr_debug_\w*log\w*)\(.*?"(of a file|lowered| can't be )"/g)) calls[text] = call;
        assert.deepEqual(calls, { "of a file": "purr_debug_log_at", lowered: "purr_debug_log_at", " can't be ": "purr_debug_own_log_at" }, out);
    }
}

// Godot's and Unreal's is a folder of its own, with assets beside its sources, and what Godot's editor says of its scenes
async function folder() {
    const project = new Project("folder", ["unity", "src", "-o", "out", "--dev"]);
    project.put("src/game.purr", GAME);
    project.put("src/game.purr.map", "host\tgodot\n");
    project.put("src/meshes/rock.mesh", "rock");
    project.put("src/game.fields", "fields 1");
    project.put("out/godot.json", '{"scene":"a"}');
    const is = () => project.known[0];
    const names = ["game.fields", "game.purr", "meshes/rock.mesh"];
    const texts = () => Object.fromEntries(names.map(name => [name, readFileSync(join(project.folder, "src", name), "utf8")]));
    await project.builds();
    assert.deepEqual([is().files, is().nodes], [texts(), '{"scene":"a"}']);
    const rest = () => readdirSync(join(project.out, ".built-of", "rest"));
    assert.equal(rest().length, 2);

    // The scenes' nodes can be others with nothing to build
    project.put("out/godot.json", '{"scene":"b"}');
    assert.match(await project.builds(), /nothing changed since the last build/);
    assert.equal(is().nodes, '{"scene":"b"}');

    // An asset saved once the compile has read them is the next build's. This one's is what was read, or nothing is said of it
    const before = project.known;
    project.put("src/game.purr", more(1));
    const had = texts();
    await project.buildsWhile(() => project.put("src/meshes/rock.mesh", "boulder"));
    const [now, ...others] = project.known;
    assert.deepEqual(others, before);
    if (now) assert.deepEqual(now.files, had);
    assert.equal(rest().length, 2, "a half known build's files are gone");
    project.put("src/game.purr", more(2));
    await project.builds();
    assert.deepEqual(is().files, texts());
    assert.equal(rest().length, 3, "an asset is there once for all builds that have it");
    // ...where a source's text is, as the compile had it by then
    const read = more(3);
    project.put("src/game.purr", read);
    await project.buildsWhile(() => project.put("src/game.purr", more(4)));
    assert.equal(is().files["game.purr"], read);

    // The last eight are kept, and the files of no other
    for (let n = 5; n < 13; n++) {
        project.put("src/game.purr", more(n));
        await project.builds();
    }
    const kept = project.known;
    assert.deepEqual(kept.map(b => b.files["game.purr"]), [12, 11, 10, 9, 8, 7, 6, 5].map(more));
    assert.deepEqual(rest().length, 2);
    assert.deepEqual(readdirSync(join(project.out, ".built-of")).sort(),
        ["builds", "rest", ...kept.flatMap(b => [".files", ".nodes", ".rest"].map(end => b.identity.slice(0, 16) + end))].sort());
}

// A page's build needn't compile again what it did last, and knows what that was of
async function web() {
    const project = new Project("web", ["web", "game", "-o", "out", "--dev"]);
    project.put("game/game.purr", GAME);
    project.put("game/tune.tweaks", "// Nothing set\n");
    const texts = () => ({ "game.purr": readFileSync(join(project.folder, "game/game.purr"), "utf8"), "tune.tweaks": "// Nothing set\n" });
    const is = () => {
        const [newest] = project.known, page = readFileSync(join(project.out, "game.js"), "utf8");
        assert.equal(newest.identity, /simulation: "(\w{64})"/.exec(page)[1]);
        assert.equal(newest.layout, /typesHash: "(\w+)"/.exec(page)[1]);
        assert.equal(newest.pack, /(game-\w+\.pack)/.exec(page)?.[1] ?? "");
        return newest;
    };
    await project.builds();
    assert.deepEqual(is().files, texts());
    const { [join(project.out, ".built-of", "builds")]: stamp } = project.stamps;
    assert.match(await project.builds(), /Purr code and assets are up to date/);
    assert.equal(project.stamps[join(project.out, ".built-of", "builds")], stamp, "what stands isn't written again");

    // Another text of the same simulation is another build
    const { identity } = is();
    project.put("game/game.purr", "// A comment\n" + GAME);
    await project.builds();
    assert.deepEqual([is().identity, is().files, project.known.length], [identity, texts(), 1]);

    project.put("game/game.purr", more(1));
    const read = texts();
    await project.buildsWhile(() => project.put("game/game.purr", more(2)));
    assert.deepEqual(is().files, read);
    await project.builds();
    assert.deepEqual(is().files, texts());

    // Where nothing says it, the game is compiled again
    rmSync(join(project.out, ".built-of"), { recursive: true });
    await project.builds();
    assert.deepEqual(is().files, texts());
    await project.builds(["--release"]);
    assert.equal(project.known.length, 1, "a page that ships leaves none of its own");
}

const version = await new Project("version", ["--version", "-o", "out"]).run([], {}, ["--version"]);
put(join(installation, "VERSION"), /^purr (\S+)/m.exec(version.said)[1]);
const done = await Promise.allSettled([unity(), folder(), web(), logs()]);
for (const { reason } of done.filter(one => one.reason)) console.error(reason);
assert(done.every(one => !one.reason), "what a build was made of is beside it");
rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
console.log("purr: an editor's build leaves what the compile read of it, and nothing where that isn't known");
