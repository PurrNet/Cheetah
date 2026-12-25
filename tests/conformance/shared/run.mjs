// One package graph, five independent lowerings, and a per-tick oracle outside Purr.
import { deepStrictEqual, ok } from "node:assert";
import { spawnSync } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { findDefaultGodot, lowerCSharp, lowerGodotGDScript, lowerUnreal, lowerWebTypeScript } from "../lower.mjs";

const here = fileURLToPath(new URL(".", import.meta.url));
const [, , cli, compiler, editor] = process.argv;
if (!cli || !compiler) throw Error("usage: node tests/conformance/shared/run.mjs <installed-purr> <purrc> [godot]");
const purr = resolve(cli), purrc = resolve(compiler);
const root = mkdtempSync(join(tmpdir(), "shared combat-"));
const library = { manifest: "../combat\n", purr };
let said = "", packages = []; // What the last run wrote to stderr; the folders of the project's packages

function run(exe, args) {
    const proc = spawnSync(exe, args, { cwd: root, encoding: "utf8", timeout: 180000,
        env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" } });
    if (proc.status !== 0) throw Error([exe, proc.error, proc.stdout, proc.stderr].join("\n"));
    said = proc.stderr;
    return args[0] === "run" ? proc.stdout + proc.stderr : proc.stdout;
}

function csharp(godot) {
    const dir = join(root, godot ? "mono" : "unity");
    mkdirSync(dir);
    copyFileSync(join(here, "Duel.cs"), join(dir, "Duel.cs"));
    const data = join(dir, "PurrShared.g.cs");
    if (godot) {
        writeFileSync(join(dir, "purr.packages"), library.manifest);
        run(purr, ["schedule", dir, "--bindings-csharp", "--write", data]);
    } else {
        const sources = packages.flatMap(folder => {
            const name = /^package (\w+)/m.exec(readFileSync(join(folder, "purr.packages"), "utf8"))[1];
            return readdirSync(folder).filter(file => file.endsWith(".purr")).flatMap(file => ["--package", name, join(folder, file)]);
        });
        writeFileSync(data, run(purrc, ["--csharp-data", ...sources]));
    }
    return lowerCSharp(root, dir, godot, true);
}

function check(frontend, lowered) {
    ok(lowered.status === "ok", frontend + ": " + lowered.reason);
    for (const helper of ["Combat.Advance(", "Combat.Rules.Place("]) ok(lowered.purr.includes(helper), frontend + " did not call the shared helper " + helper);
    const dir = join(root, frontend + "-game");
    mkdirSync(dir);
    const observe = readFileSync(join(here, "observe.purr"), "utf8");
    writeFileSync(join(dir, "game.purr"), lowered.purr + "\n" + (frontend === "unreal" ? observe.replaceAll(/\bDuel\b/g, "ADuel") : observe));
    const text = run(purr, ["run", dir, "--project-packages", join(root, "game"), "--frames", "256", "--seed", "4057"]);
    const rows = [...text.matchAll(/DUEL ((?:-?\d+[ \t]+){6}-?\d+)/g)].map(m => m[1].split(/\s+/).map(Number));
    deepStrictEqual(rows.length, 240, frontend + " must produce every tick");
    let health = 100, armor = 0, score = 0, wins = 0, x = 3, y = 5;
    for (let turn = 1; turn <= 240; turn++) {
        const guard = turn % 4 === 0;
        armor = Math.min(8, Math.max(0, armor + (guard ? 3 : -1)));
        const hit = Math.max(1, turn * 13 % 17 - armor);
        health = Math.max(0, (health || 100) - hit);
        if (!health) wins++;
        else if (!guard) score += hit;
        x = (x + turn * 2) % 7, y++;
        const latest = Math.min(3, turn) * 100 + hit, reach = x + y * 10 + turn + (turn % 2 ? 10000 : 0);
        deepStrictEqual(rows[turn - 1], [turn, health, armor, score, wins, latest, reach], frontend + " tick " + turn);
    }
    console.log(frontend + " matched 240 ticks: " + rows.at(-1).join(" "));
}

try {
    for (const name of ["combat", "balance"]) cpSync(join(here, name), join(root, name), { recursive: true });
    const project = join(root, "game");
    mkdirSync(project);
    writeFileSync(join(project, "purr.packages"), library.manifest);
    run(purr, ["schedule", project, "--bindings", "--write", join(root, "shared.json"), "--messages", "json"]);
    packages = JSON.parse(said.trim().split("\n").at(-1)).reads.filter(read => read.kinds?.includes(".c")).map(read => read.file);
    const lowered = {
        unity: csharp(false),
        "godot-csharp": csharp(true),
        unreal: lowerUnreal(root, purr, [join(here, "Duel.h")], "duel", library),
        web: await lowerWebTypeScript(root, join(here, "duel.ts"), "duel", library),
        godot: lowerGodotGDScript(root, editor ? resolve(editor) : findDefaultGodot(), [join(here, "duel.gd")], "duel", [], library),
    };
    for (const [host, value] of Object.entries(lowered)) ok(value.status === "ok", host + ": " + value.reason);
    for (const [host, value] of Object.entries(lowered)) check(host, value);
} finally {
    rmSync(root, { force: true, recursive: true });
}
