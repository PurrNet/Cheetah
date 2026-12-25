// `purr unity` over a Unity project with simulated classes (tests/unity_identities/project) writes a schema.json that
// names them, and the schema of the game as a player has it names them too, so neither game's C# has a component
// script of a class the game's own C# is the script of (build.c: write_unity_schema and find_player_schema, each
// through with_identities). The build's own path as far as it goes without Unity or a C compiler: purr reads the
// project, lowers the game and writes its C for real, the controlled compiler of build_overlap_test.mjs stands for
// clang, and what it links as the game's library is one that gives a schema as a game's does
// (tests/unity_schema_library.c): the sample's, with its Spinner named Health, as the project's class is.
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, appendFileSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";

const [purr, compiler, library, fixture, sample, work] = process.argv.slice(2).map(path => resolve(path));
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
function put(path, text) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
}
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");

// The project, with a component only the editor's game has, so a player's game is another and has a schema of its own
const project = join(root, "project"), assets = join(project, "Assets"), out = join(root, "out");
cpSync(fixture, project, { recursive: true });
appendFileSync(join(assets, "Game.purr"), "\n#if DEBUG\ncomponent Cheat { int level; }\n#endif\n");
const schema = join(root, "given.json");
const given = readFileSync(sample, "utf8").replaceAll('"Spinner"', '"Health"');
assert(given.includes('"Health"') && given.includes('"Ball"') && !given.includes('"identities"'), "the sample's schema has a Spinner and a Ball");
writeFileSync(schema, given);

const env = { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_LIBRARY: library,
    PURR_TEST_UNITY_SCHEMA: schema, LLVM_ROOT: dirname(tools), PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}` };
delete env.PURRC_TIMES;

function run(args) {
    const child = spawn(join(bin, `purr${suffix}`), args, { env, windowsHide: true, stdio: ["ignore", "pipe", "pipe"] });
    let said = "";
    child.stdout.on("data", data => said += data);
    child.stderr.on("data", data => said += data);
    const timer = setTimeout(() => child.kill(), 240000); // For a run that hangs
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => { clearTimeout(timer); accept({ code, said }); });
    });
}

try {
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec((await run(["--version"])).said)[1]);

    // As the editor's package runs it: the game's folder is the project's Assets
    const { code, said } = await run(["unity", assets, "--assets", assets, "-o", out]);
    assert.equal(code, 0, `purr unity builds the project's game:\n${said}`);
    assert(existsSync(join(out, "schema.json")), `purr unity wrote the build's schema:\n${said}`);
    const written = JSON.parse(readFileSync(join(out, "schema.json"), "utf8"));
    assert.equal(written.game, "Bounce", "the schema is the library's own");
    const named = Object.fromEntries((written.identities ?? []).map(identity => [identity.name, identity]));
    assert.deepEqual(named["Health"], { name: "Health", class: "Health", assembly: "Assembly-CSharp", commands: [] }, said);
    assert.deepEqual(named["Game.Enemy"]?.commands, [{ name: "Game.Enemy_Poison", method: "Poison" }, { name: "Game.Enemy_Heal", method: "Heal" }]);
    assert.equal(named["Units.Turret"]?.assembly, "Units", "a package's class too");

    // The game as a player has it (without DEBUG, so without Cheat) is another game, built beside the editor's, and
    // its schema names the classes too: the C# written from each has Ball's script and none of Health's, and so has
    // the package's, which is both
    assert(!/doesn't build without DEBUG/.test(said), `the player's game builds:\n${said}`);
    assert(existsSync(join(out, "player", `game-1${process.platform === "win32" ? ".dll" : process.platform === "darwin" ? ".dylib" : ".so"}`)),
        `the player's game is built beside the editor's:\n${said}`);
    const library = join(project, "Library"), generated = join(project, "Packages", "dev.purrnet.cheetah.generated");
    for (const [code, whose] of [[join(library, "Purr.editor-code"), "the editor's game's"], [join(library, "Purr.player-code"), "a player's game's"],
        [generated, "the package's"]]) {
        assert(existsSync(join(code, "Components", "Ball.cs")), `${whose} C# has a component's script:\n${said}`);
        assert(!existsSync(join(code, "Components", "Health.cs")), `${whose} C# has no script of a simulated class`);
    }
    console.log("ok: purr unity's schema names the project's simulated classes, for the editor's game and a player's");
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
