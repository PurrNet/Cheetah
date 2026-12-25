// `purr unity` says which purr built the host Unity loads and each game's library (build.c, made_by; purr/host.h's
// PURR_HOST_LIBRARY_MADE_BY), and once its installation changes (purr installed again, or a development purr built
// again, while the editor is open) it builds the host again with the next game, so both say the new purr. With the controlled compiler/linker of build_overlap_test.mjs: what purr writes and compiles is checked
// without compiling C or loading a game (the loader's side is platform/tests/reload.mjs's).
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, utimesSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";

const [purr, compiler, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const tools = join(root, "tools", "bin"), events = join(root, "events");
for (const folder of [bin, tools, events]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
cpSync(purr, join(bin, `purr${suffix}`));
cpSync(compiler, join(tools, `clang${suffix}`));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
const saved = new Date("2021-01-01T00:00:00Z");
function put(path, text, time = saved) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    utimesSync(path, time, time);
}
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");
const links = join(root, "links");
const env = { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2",
    PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_LINKS: links, LLVM_ROOT: dirname(tools), PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}` };
delete env.PURRC_TIMES;

function once(args, extra) {
    const child = spawn(join(bin, `purr${suffix}`), args, { env: { ...env, ...extra }, windowsHide: true, stdio: ["ignore", "pipe", "pipe"] });
    let said = "";
    child.stdout.on("data", data => said += data);
    child.stderr.on("data", data => said += data);
    const timer = setTimeout(() => child.kill(), 120000);
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => { clearTimeout(timer); accept({ code, said }); });
    });
}

const game = join(root, "game"), out = join(root, "out"), gen = join(out, "gen");
const text = /"([^"\n]+ \([0-9a-f]{16}\))"/;
// Which purr the game's library says built it, and which the host says: each as purr wrote its C
const library = () => text.exec(readFileSync(join(gen, "library.c"), "utf8"))?.[1];
const host = () => text.exec(readFileSync(join(gen, "embed_host.c"), "utf8"))?.[1];
const compiled = name => existsSync(join(events, name));
const forget = () => { for (const name of readdirSync(events)) rmSync(join(events, name), { force: true }); };

try {
    const version = await once(["--version"]);
    assert.equal(version.code, 0, version.said);
    const versionText = /^purr (\S+)/m.exec(version.said)[1];
    put(join(installation, "VERSION"), versionText);
    put(join(game, "game.purr"), "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { state.value = 1; }\n");

    // The controlled linker's library is no library, so purr can't read the game's schema from it and says the game
    // didn't build: what it wrote and compiled before that is what's checked
    async function builds(what) {
        const { said } = await once(["unity", game, "-o", out]);
        assert(library() && host(), `${what}:\n${said}`);
        return said;
    }
    await builds("purr unity builds the game");
    const first = library();
    assert(first, `the game's library says which purr built it:\n${readFileSync(join(gen, "library.c"), "utf8")}`);
    assert(first.startsWith(`${versionText} (`), `by its version and a number of what it builds with: ${first}`);
    assert.equal(host(), first, "the host says the same purr");
    assert.match(readFileSync(join(gen, "embed_host.c"), "utf8"), /__attribute__\(\(constructor\)\)[^]*purr_embed_made_by\("/,
        "as it's loaded");
    assert.match(readFileSync(join(gen, "library.c"), "utf8"), /const char \*purr_host_library_made_by\(void\)/);
    assert(compiled("embed_host.c") && compiled("library.c"), "both were compiled");
    const embed = readdirSync(out).find(name => /purr_embed\.(dll|so|dylib)$/.test(name));
    assert(embed, `the host is linked: ${readdirSync(out)}`);
    // The package finds each call by its name. Keep them even without a direct
    // caller, including in the generated Windows export file.
    const retain = process.platform === "darwin" ? "-Wl,-u,_" : "-Wl,-u,";
    const kept = readFileSync(links, "utf8").split("\n").filter(arg => arg.startsWith(retain + "purr_embed_"))
        .map(arg => arg.slice(retain.length));
    assert(kept.includes("purr_embed_consensus_room"), "the host reaches a NetworkManager's Consensus rooms");
    assert(kept.includes("purr_embed_consensus_roster"), "the host says who is in them");
    if (process.platform === "win32")
        assert.deepEqual(readFileSync(join(gen, "purr_embed.def"), "utf8").trim().split(/\s+/), ["EXPORTS", ...kept]);

    // The game changes and the installation doesn't: the same purr builds it, and the host stays as it is
    forget();
    const hostLinked = statSync(join(out, embed), { bigint: true }).mtimeNs;
    put(join(game, "game.purr"), "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { state.value = 22; }\n",
        new Date("2021-02-01T00:00:00Z"));
    await builds("a change of the game builds it");
    assert.equal(library(), first, "the same purr built the next game");
    assert.equal(host(), first);
    assert(!compiled("embed_host.c"), "the host isn't compiled again for it");
    assert.equal(statSync(join(out, embed), { bigint: true }).mtimeNs, hostLinked, "the host isn't linked again");

    // The installation changes, each of its parts in turn (the platform layer's library, a header, the engine's
    // sources): the next build is another purr's, and the host is built again with it,
    // so the next Play's host and game are one purr's. A Play still running keeps the host it loaded, which says so.
    const parts = [
        ["the platform layer's library", () => put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\nnew\n")],
        ["a header", () => put(join(installation, "include", "purr", "run.h"), "// fixture\n", new Date("2021-03-01T00:00:00Z"))],
        ["the engine's sources", () => put(join(installation, "src", "engine", "engine.c"), "// engine source\n// more\n")],
        ["an engine file that's new", () => put(join(installation, "src", "engine", "more.c"), "// more of the engine\n")],
    ];
    let last = first;
    const seen = new Set([first]);
    for (const [what, change] of parts) {
        forget();
        change();
        const said = await builds(`a build after ${what} changed`);
        const now = library();
        assert(now && !seen.has(now), `${what} changed: another purr than ${[...seen]} built it, ${now}\n${said}`);
        assert(now.startsWith(`${versionText} (`), now);
        assert.equal(host(), now, `${what} changed: the host is built again by the same purr as the game`);
        assert(compiled("embed_host.c") && compiled("library.c"), `${what} changed: both are compiled again\n${said}`);
        seen.add(now);
        last = now;
    }
    // ...and it stays that purr from then on
    forget();
    await builds("a build with nothing of the installation changed");
    assert.equal(library(), last);
    assert.equal(host(), last);
    assert(!compiled("embed_host.c"), "the host isn't built again for nothing");

    // purr run's watching host says its purr too, and its game's library the same: the host's main is given the text
    // (purr_run_desc.made_by) and library.c exports it. Only the controlled linker's inert program runs here, which
    // loads nothing, opens no window and ends at once, so the run isn't hidden.
    const played = join(root, "played");
    put(join(played, "game.purr"), "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { state.value = 1; }\n");
    const ran = await once(["run", played], { PURR_HIDDEN: "0" });
    const texts = [];
    (function walk(folder) {
        for (const entry of readdirSync(folder, { withFileTypes: true })) {
            if (entry.isDirectory()) walk(join(folder, entry.name));
            else if (entry.name === "host.c" || entry.name === "library.c") texts.push(join(folder, entry.name));
        }
    })(join(played, ".purr"));
    const hostC = texts.find(path => path.endsWith("host.c")), libraryC = texts.find(path => path.endsWith("library.c"));
    assert(hostC && libraryC, `purr run wrote its host and library:\n${ran.said}\n${texts}`);
    const runs = /\.made_by = "([^"\n]+ \([0-9a-f]{16}\))"/.exec(readFileSync(hostC, "utf8"))?.[1];
    assert(runs && runs.startsWith(`${versionText} (`), `purr run's host says which purr built it:\n${readFileSync(hostC, "utf8")}`);
    assert.match(readFileSync(libraryC, "utf8"), /const char \*purr_host_library_made_by\(void\)/);
    assert.equal(text.exec(readFileSync(libraryC, "utf8"))?.[1], runs, "and its game's library the same purr");
    assert.equal(runs, last, "which is the purr the installation is now, for purr unity and purr run alike");
    console.log("ok: purr unity says which purr built the host and the game, and builds the host again when its installation changes");
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
