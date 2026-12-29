// `purr server-check` (compiler/cli/server_check.c): the program beside a server that checks who joins, started as the
// server starts it: one that says it's ready, one that ends or is no program, a server with none, another system's with
// this machine's program in its place. And with --build, a server built where an older one was, whose check goes, and not
// before the new server is there.
//
//   node server_check_test.mjs <purr>
//   node server_check_test.mjs <an installed purr> --build
import assert from "node:assert/strict";
import { existsSync, mkdirSync, mkdtempSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, relative, resolve } from "node:path";
import { run, start } from "../../../tools/test_program.mjs";

const purr = resolve(process.argv[2]);
// With spaces, as a path can have, and by its real path: macOS' is a link, which a relative path out of it misses
const work = realpathSync(mkdtempSync(join(tmpdir(), "purr server check ")));
const askFrom = async (cwd, ...args) => {
    const { code, late, why, out } = await run(purr, args, { what: "purr", seconds: 600, cwd });
    if (late) throw new Error(`${why}\n${out}`);
    return { code, said: out };
};
const ask = (...args) => askFrom(work, ...args);
const suffix = process.platform === "win32" ? ".exe" : "";
const server = join(work, "my game-server"), file = `${server}.authenticator`;
const beside = (script, ...lines) => {
    mkdirSync(`${server}.auth/game`, { recursive: true });
    writeFileSync(`${server}.auth/check.mjs`, script);
    writeFileSync(file, [process.execPath, "my game-server.auth/check.mjs", ...lines, ""].join("\n"));
};

const ready = `console.log("purr-auth ready");`;

async function checks() {
    // Ready, with what it's given and what it says first; it ends as its input does
    beside(`import { writeFileSync } from "node:fs";
        console.log("loading", process.argv[2]);
        process.stdin.on("end", () => writeFileSync("ended", process.cwd())).resume();
        setTimeout(() => console.log("purr-auth ready"), 200);`, "two words");
    let ran = await ask("server-check", server + suffix);
    assert.equal(ran.code, 0, ran.said);
    assert.match(ran.said, /^loading two words\r?\n$/);
    assert.ok(existsSync(join(work, "ended")), "it was told to end, and run in the server's folder");

    // One that throws as it starts, whose words are there with purr's
    beside(`throw new Error("STEAM_KEY isn't set");`);
    ran = await ask("server-check", server);
    assert.equal(ran.code, 1);
    assert.match(ran.said, /STEAM_KEY isn't set[^]*\(.*my game-server\.authenticator\) ended before it could check a player, and a server whose check doesn't start lets nobody in/);

    // One that says it's ready as it ends is ready; one whose line only starts so isn't
    beside(`console.log("purr-auth ready");`);
    assert.equal((await ask("server-check", server)).code, 0);
    beside(`console.log("purr-auth ready soon"); console.log("x".repeat(10000)); process.stdout.write("purr-auth read");`);
    ran = await ask("server-check", server);
    assert.equal(ran.code, 1);
    assert.ok(ran.said.includes("purr-auth ready soon") && ran.said.includes("x".repeat(10000)), "what it prints is whole");
    assert.match(ran.said, /purr-auth read\r?\n/, "...with a last line it didn't end");

    // No program, an empty file, no file, no server named
    writeFileSync(file, "./my game-server.auth/nothing\n");
    ran = await ask("server-check", server);
    assert.equal(ran.code, 1);
    assert.match(ran.said, /can't start the program that .*my game-server\.authenticator names \(.+\)\. Build the server again/);
    writeFileSync(file, "\n");
    assert.match((await ask("server-check", server)).said, /names \(it names none\)/);
    rmSync(file);
    ran = await ask("server-check", server);
    assert.equal(ran.code, 1);
    assert.match(ran.said, /there's no .*my game-server\.authenticator, so this server has no check of who joins\. Set the game's authenticator/);
    for (const wrong of [[], [server, "--with"], ["--with", server], [server, "x", "y"]]) assert.equal((await ask("server-check", ...wrong)).code, 2, wrong.join(" "));

    // Another system's: this machine's own program in place of its, unless the game's half has libraries of that system
    beside(ready);
    writeFileSync(file, "./my game-server.auth/node\nmy game-server.auth/check.mjs\n");
    assert.equal((await ask("server-check", server)).code, 1, "the program it names isn't there");
    assert.equal((await ask("server-check", server, "--with", process.execPath)).code, 0);
    mkdirSync(join(work, "elsewhere"));
    ran = await askFrom(join(work, "elsewhere"), "server-check", server, "--with", relative(join(work, "elsewhere"), process.execPath));
    assert.equal(ran.code, 0, `a path from where it's asked: ${ran.said}`);
    beside("process.exit(1)");
    assert.equal((await ask("server-check", server, "--with", process.execPath)).code, 1);
    mkdirSync(`${server}.auth/game/addons/store`, { recursive: true });
    writeFileSync(`${server}.auth/game/addons/store/libstore.so`, "");
    assert.equal((await ask("server-check", server, "--with", process.execPath)).code, 0, "one with Linux' libraries is the server's to try");
}

// A server built where an older one is: its check goes once the new one is there, and a build that fails leaves both
async function builds() {
    const game = join(work, "game");
    mkdirSync(game);
    writeFileSync(join(game, "main.purr"), "this isn't a game\n");
    beside(ready);
    const build = () => ask("build", game, "--server", "--dev", "-o", server + suffix);
    let ran = await build();
    assert.notEqual(ran.code, 0);
    assert.match(ran.said, /main\.purr/, "the game's own error");
    assert.ok(existsSync(file) && existsSync(`${server}.auth/check.mjs`), "a build that fails leaves the old server its check");
    writeFileSync(join(game, "main.purr"), "component Score { int value; }\n\nscene Main { }\n\nevent(EarlySpawned) Setup(with Main)\n{\n    Spawn(Score);\n}\n\nsystem Count(mut Score score)\n{\n    score.value += 1;\n}\n");
    if (process.platform === "win32") {
        // One that still runs holds its file
        const held = start(process.execPath, ["-e", "const f = require('fs').openSync(process.argv[1]); console.log('open'); setInterval(() => f, 1000)", `${server}.auth/check.mjs`], { cwd: `${server}.auth`, what: "the old check", seconds: 900 });
        await held.says("open");
        ran = await build();
        await held.stop();
        assert.notEqual(ran.code, 0, ran.said);
        assert.match(ran.said, /can't delete .*my game-server\.auth, an older build's check of who joins\. Stop the server that uses it, then build again/);
        assert.ok(!existsSync(file), "...and names it no more, so the old server lets no one in");
    }
    ran = await build();
    assert.equal(ran.code, 0, ran.said);
    assert.ok(existsSync(server + suffix) && !existsSync(file) && !existsSync(`${server}.auth`), "the new server has none of the old one's");
}

try {
    if (process.argv[3] === "--build") await builds();
    else await checks();
    console.log("server-check: ok");
} finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 20, retryDelay: 200 });
}
