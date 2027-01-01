import test from "node:test";
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { once } from "node:events";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { basename, dirname, join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { currentHost, executableName, makeZip, sha256 } from "./fetch_conformance.mjs";

const root = resolve(import.meta.dirname, "..");
const read = file => readFileSync(file, "utf8");
const json = file => JSON.parse(read(file));
const run = (cwd, command, args) => execFileSync(command, args, { cwd, encoding: "utf8", timeout: 60000 });
const unity = "unity/dev.purrnet.cheetah";
const web = "web/packages";
const godot = "godot/addons";
const host = currentHost() === "windows-arm64" ? "windows-x64" : currentHost();
const archiveName = `purr-${host}.zip`;

function scratch(t) {
    const dir = mkdtempSync(join(tmpdir(), "Purr install 雪 "));
    t.after(() => rmSync(dir, { recursive: true, force: true, maxRetries: 3 }));
    return dir;
}

function npm(dir, cache, ...args) {
    const flags = ["--offline", "--no-update-notifier", "--ignore-scripts", "--no-audit", "--no-fund", "--cache", cache];
    // Avoid a command shell around paths (npm.cmd on Windows).
    const cli = process.env.npm_execpath ?? join(dirname(process.execPath), "node_modules/npm/bin/npm-cli.js");
    return process.platform === "win32" ? run(dir, process.execPath, [cli, ...flags, ...args])
        : run(dir, "npm", [...flags, ...args]);
}

function stage(work, version, routes) {
    const tree = join(work, version);
    for (const path of ["VERSION", "frontends/registry.json", "frontends/catalog.json",
        unity, godot, "unreal/Purr", "unreal/PurrNet", "unreal/native/purr_unreal.h", ...["vite", "cheetah", "three", "pixi", "pixi3d", "phaser", "r3f", "babylon", "ts-plugin", "consensus", "create-purr"].map(name => join(web, name))]) {
        cpSync(join(root, path), join(tree, path), {
            recursive: true, filter: path => basename(path) !== "node_modules",
        });
    }
    const libraries = [...read(join(tree, godot, "purr/purr.gdextension"))
        .matchAll(/res:\/\/addons\/purr\/bin\/([^"]+)"/g)].map(match => match[1]);
    assert.ok(libraries.length);
    const unreal = ["purr_unreal.dll", "libpurr_unreal.dylib", "libpurr_unreal.so"];
    for (const name of [...libraries, ...unreal]) writeFileSync(join(tree, name), version);
    const tools = json(join(tree, "frontends/registry.json")).frontends.flatMap(fe => fe.toolchainFiles ?? []);
    const archives = ["windows-x64", "macos-arm64", "linux-x64"].map(system => {
        const name = `purr-${system}.zip`;
        const zip = makeZip({
            [system.startsWith("windows") ? "bin/purr.exe" : "bin/purr"]: version,
            ...Object.fromEntries(tools.map(path => [path, version])),
        });
        writeFileSync(join(tree, name), zip);
        routes.set(`/v${version}/${name}`, zip);
        return { host: system, name, bytes: zip.length, sha256: sha256(zip) };
    });
    run(tree, process.execPath, [join(root, "tools/release.mjs"), version, tree, "--root", tree]);
    const packs = {};
    for (const name of ["create-purr", "cheetah", "vite"]) {
        const output = npm(join(tree, web, name), join(work, "npm"), "pack", "--json", "--pack-destination", tree);
        packs[name] = join(tree, JSON.parse(output)[0].filename);
    }
    return { tree, version, archives, libraries, packs };
}

function install(project, release) {
    const { tree, packs } = release;
    if (!existsSync(project)) {
        mkdirSync(project);
        writeFileSync(join(project, "package.json"), '{"private":true}');
        writeFileSync(join(project, "player.txt"), "keep me");
    }
    npm(project, join(dirname(project), "npm"), "install", packs["create-purr"], packs.cheetah);
    // Inspect the shipped plugin itself, without downloading its third-party dependency graph.
    const vite = join(project, "packed vite");
    rmSync(vite, { recursive: true, force: true });
    mkdirSync(vite, { recursive: true });
    run(vite, "cmake", ["-E", "tar", "xf", packs.vite]);
    for (const [source, target] of [[unity, "Packages/dev.purrnet.cheetah"], [godot, "addons"]]) {
        // On Windows, Node 24's native copy crashes the process in a folder named like these, and fails to write over a
        // file. A filter has it copy in JS, into a folder that's gone
        rmSync(join(project, target), { recursive: true, force: true });
        cpSync(join(tree, source), join(project, target), { recursive: true, filter: () => true });
    }
}

function verify(project, release) {
    const { version, archives, libraries } = release;
    const plugin = join(project, "packed vite/package");
    const upm = join(project, "Packages/dev.purrnet.cheetah");
    for (const path of [upm, plugin, join(project, "node_modules/create-purr"),
        join(project, "node_modules/@purrnet/cheetah")]) {
        assert.equal(json(join(path, "package.json")).version, version);
    }
    for (const path of [join(upm, "Release~/purr.json"), join(plugin, "purr.json"),
        join(project, "addons/purr/purr.json")]) {
        assert.deepEqual(json(path).archives, archives);
    }
    for (const addon of ["purr", "purrnet"]) {
        assert.equal(read(join(project, "addons", addon, "plugin.cfg")).match(/^version="([^"]+)"/m)?.[1], version);
    }
    for (const name of libraries) assert.equal(read(join(project, "addons/purr/bin", name)), version);
    assert.equal(read(join(project, "player.txt")), "keep me");
    run(project, process.execPath, ["--input-type=module", "-e", "import '@purrnet/cheetah'"]);
    const game = join(project, "My game café " + version);
    if (!existsSync(game)) {
        run(project, process.execPath, ["node_modules/create-purr/index.mjs", game]);
        assert.ok(existsSync(join(game, ".gitignore")));
        assert.ok(existsSync(join(game, "src/runner.ts")));
    }
    const pkg = json(join(game, "package.json"));
    assert.equal(pkg.dependencies["@purrnet/cheetah"], "^" + version);
    assert.equal(pkg.dependencies["@purrnet/three"], "^" + version);
    assert.equal(pkg.devDependencies["@purrnet/vite"], "^" + version);
    // The packed create-purr holds every renderer's templates
    for (const [renderer, page] of [["pixi", "main.ts"], ["phaser", "main.ts"], ["r3f", "App.tsx"], ["babylon", "main.ts"], ["pixi3d", "main.ts"]]) {
        const made = join(project, `${renderer} ${version}`);
        if (!existsSync(made)) run(project, process.execPath, ["node_modules/create-purr/index.mjs", made, "--renderer", renderer]);
        for (const file of [".gitignore", "AGENTS.md", ".mcp.json", "src/runner.ts", "src/invite.ts", "publish-game.mjs", "src/" + page]) assert.ok(existsSync(join(made, file)), file);
        assert.equal(json(join(made, "package.json")).dependencies["@purrnet/" + renderer], "^" + version);
    }
}

test("two offline npm consumers upgrade and roll back with one shared CLI cache", async t => {
    const work = scratch(t);
    const routes = new Map(), requests = [];
    const old = stage(work, "0.91.0", routes);
    const next = stage(work, "0.92.0", routes);
    const a = join(work, "One été"), b = join(work, "Two 二");
    const cache = join(work, "CLI cache");
    const server = createServer((req, res) => {
        requests.push(req.url);
        if (!routes.has(req.url)) res.writeHead(404);
        res.end(routes.get(req.url));
    });
    server.listen(0, "127.0.0.1");
    await once(server, "listening");
    t.after(() => { if (server.listening) server.close(); });
    for (const key of ["PURR", "PURR_COMMAND", "PURR_TOOLCHAINS", "PURR_RELEASES"]) {
        const previous = process.env[key];
        t.after(() => { if (previous === undefined) delete process.env[key]; else process.env[key] = previous; });
        delete process.env[key];
    }
    process.env.PURR_TOOLCHAINS = cache;
    process.env.PURR_RELEASES = `http://127.0.0.1:${server.address().port}`;
    async function check(project, release) {
        verify(project, release);
        const file = join(project, "packed vite/package/dist/toolchain.js");
        const { findPurr } = await import(pathToFileURL(file).href + "?v=" + release.version);
        const command = await findPurr(undefined, project);
        const hash = release.archives.find(item => item.host === host).sha256;
        assert.equal(command, join(cache, release.version + "-" + hash.slice(0, 12), "bin", executableName()));
        assert.equal(read(join(dirname(command), "purr-cs.dll")), release.version);
        assert.equal(read(command), release.version); // marker bytes, never executed
    }
    install(a, old);
    await check(a, old);
    install(b, old);
    await check(b, old);
    install(a, next);
    await check(a, next);
    assert.deepEqual(requests, [old, next].map(r => `/v${r.version}/${archiveName}`));
    await new Promise(resolve => server.close(resolve));
    await check(b, old);
    install(b, next);
    rmSync(join(b, "node_modules"), { recursive: true });
    npm(b, join(work, "empty npm cache"), "ci");
    await check(b, next);
    install(a, old);
    await check(a, old);
    await check(b, next);
});

// Only opt in for an archive built by this checkout's package preset.
const version = process.env.PURR_TEST_PACKAGE_VERSION;
test("the packaged CLI builds from a relocated installation and project", {
    skip: version ? false : "set PURR_TEST_PACKAGE_VERSION after packaging this checkout",
}, t => {
    const work = scratch(t);
    const installation = join(work, "Tools été");
    const project = join(work, "Game 二");
    mkdirSync(installation);
    mkdirSync(project);
    run(installation, "cmake", ["-E", "tar", "xf", join(root, "build/dist", archiveName)]);
    const command = join(installation, "bin", executableName());
    assert.equal(run(project, command, ["--version"]).split(/\s+/).slice(0, 2).join(" "), "purr " + version);
    writeFileSync(join(project, "main.purr"),
        "singleton Count { int n; }\nsystem Tick(mut Count c) { c.n += 1; }\nscene Main { }\n");
    const output = join(project, process.platform === "win32" ? "My build 雪.exe" : "My build 雪");
    run(work, command, ["build", project, "-o", output]);
    assert.ok(existsSync(output), `missing native game at ${output}`);
    assert.ok(!existsSync(join(project, ".purr/native-debug/engine")), "a plain game takes the engine that came with purr");

    // The release runs this test on each host. A correct build alone could hide a
    // relocation miss: also prove the staged libraries replaced the native jobs.
    const libs = join(installation, "lib/editor");
    const pic = process.platform === "linux" ? "-pic" : "";
    const editor = (name, supplied, ...level) => {
        const cwd = join(work, name), assets = join(cwd, "Assets");
        mkdirSync(assets, { recursive: true });
        writeFileSync(join(assets, "purr.packages"), "box2d\nbox3d\n");
        // The value of Squares is worked out by a program of its own, which has the engine too
        writeFileSync(join(assets, "game.purr"), "scene Main { }\nsingleton Count { int n; }\nconst List<int> Squares = Made();\n"
            + "List<int> Made() { mut List<int> l = []; for (mut int i = 0; i < 4; i++) l.Add(i * i); return l; }\n"
            + "system Tick(mut Count c) { c.n += Squares[2]; }\n");
        const env = { ...process.env };
        for (const key of ["SDKROOT", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "MACOSX_DEPLOYMENT_TARGET"])
            delete env[key];
        execFileSync(command, ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--dev", "--batch", ...level],
            { cwd, env, windowsHide: true, stdio: "pipe", timeout: 600000 });
        const cache = join(assets, ".purr/native-debug" + level.join(""));
        for (const [part, folder] of [["engine", "engine" + pic], ["box2d", "c" + pic + "/packages/Box2D"],
            ["box3d", "c" + pic + "/packages/Box3D"]]) {
            assert.equal(existsSync(join(cache, `editor-${part}.check`)), supplied, `${name}: ${part} validation`);
            assert.equal(existsSync(join(cache, folder)), !supplied, `${name}: ${part} source compilation`);
        }
        // That program runs on this machine at whatever level, so the game's own doesn't matter to it
        const program = readdirSync(join(assets, ".purr/build-code"));
        assert.ok(program.includes("results.bin"), `${name}: build code ran`);
        assert.equal(program.some(f => f.startsWith("engine-")), !existsSync(join(libs, "libengine.a")), `${name}: build code's engine`);
        return ["game-hash", "gen/game_identity.c", "schema.json", "schedule.json"]
            .map(f => read(join(cwd, "Library/Purr", f)).replaceAll(name, "")); // The schedule says where the game's lines are
    };
    const expected = editor("Editor fresh", true);
    // Unity's Play Optimized asks for -O3, which the libraries have: it takes them too, and makes the same game.
    // Another level is the engine's as well, so it's compiled.
    assert.deepEqual(editor("Editor optimized", true, "-O3"), expected);
    assert.deepEqual(editor("Editor O1", false, "-O1"), expected);
    // Damage only the disposable extraction. Missing, damaged and incompatible
    // archives must each take the ordinary source path, with the same result.
    rmSync(join(libs, "libengine.a"));
    writeFileSync(join(libs, "libbox2d.a"), "truncated");
    writeFileSync(join(libs, "box3d.sha256"), "0".repeat(64));
    assert.deepEqual(editor("Editor fallback", false), expected);
});
