// Writes a release's version into the tree for every frontend registered in frontends/registry.json,
// with the archives each frontend's purr.json fetches and any native extension libraries it loads:
//
//   node tools/release.mjs <version> <folder of a release's files> [--root <the tree, this one otherwise>]
//   node tools/release.mjs --lay <frontend> <folder>    what that frontend's own repository holds, written there
//   node tools/release.mjs --lay-sample <frontend> <folder>    the optional project with the same plugin
//   node tools/release.mjs --notes <file>    the release's notes, given as a JSON string, written there as GitHub takes them
//
// The folder has purr-<system>.zip for each system, each holding every file a frontend with a built feature names in
// its `toolchainFiles` (Godot C#'s bin/purr-cs.dll), and any native libraries declared in registry.json (such as the
// Godot extension's libraries in purr.gdextension). VERSION, every registered frontend's versionFiles, and every
// registered purr.json are validated before anything is written. Every system an editor runs on must have its archive
// and its library: a release with one missing would leave that system's projects with no purr, or with an addon that
// doesn't load.

import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { copyFileSync, cpSync, existsSync, mkdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { loadFrontends, updateVersionText } from "./frontends.mjs";

// The systems a release is for, each as the package's editor code names it (PurrToolchain.Host)
const systems = ["windows-x64", "macos-arm64", "linux-x64"];

function fail(message) {
    console.error(`release: ${message}`);
    process.exit(1);
}

// The names of the files a zip archive lists at its end (its central directory), or null where it isn't one. purr's
// archives are under 4 GB and 65,535 files, which the plain end record counts.
function zipEntries(bytes) {
    for (let end = bytes.length - 22; end >= Math.max(0, bytes.length - 65557); end--) {
        if (bytes.readUInt32LE(end) !== 0x06054b50) continue;
        const count = bytes.readUInt16LE(end + 10);
        let at = bytes.readUInt32LE(end + 16);
        const names = new Set();
        for (let i = 0; i < count; i++) {
            if (at + 46 > bytes.length || bytes.readUInt32LE(at) !== 0x02014b50) return null;
            const nameLength = bytes.readUInt16LE(at + 28), extra = bytes.readUInt16LE(at + 30), comment = bytes.readUInt16LE(at + 32);
            names.add(bytes.toString("utf8", at + 46, at + 46 + nameLength).replace(/\\/g, "/").replace(/^\.\//, ""));
            at += 46 + nameLength + extra + comment;
        }
        return names;
    }
    return null;
}

const args = process.argv.slice(2);
let root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const at = args.indexOf("--root");
if (at >= 0) {
    if (!args[at + 1]) fail("--root needs a folder to write to");
    root = resolve(args[at + 1]);
    args.splice(at, 2);
}
if (args.includes("--targets")) {
    const asJson = args.includes("--json");
    const { registry } = loadFrontends(root);
    const targets = registry.frontends
        .filter((fe) => fe.release?.enabled)
        .map((fe) => ({
            id: fe.id,
            name: fe.name,
            repo: fe.release.repo,
            secret: fe.release.secret,
            sourceDir: fe.release.sourceDir,
            targetDir: fe.release.targetDir,
        }));
    if (asJson) {
        console.log(JSON.stringify(targets, null, 2));
    } else {
        for (const t of targets) {
            console.log([t.id, t.name, t.repo, t.secret, t.sourceDir, t.targetDir].join("\t"));
        }
    }
    process.exit(0);
}
// GitHub refuses a release whose notes are over 125,000 characters. Notes past the limit say each commit by its short
// hash, which GitHub links itself, then not at all, and as a last resort end early, with the link to every change on top.
if (args[0] === "--notes") {
    if (!args[1]) fail("usage: node tools/release.mjs --notes <file>, with the notes as a JSON string on its input");
    const limit = 124000;
    const fits = (text) => Buffer.byteLength(text) <= limit;
    const commit = / \(\[([0-9a-f]{7,40})\]\([^()\s]*\/commit\/[0-9a-f]{40}\)\)/g;
    let notes = JSON.parse(readFileSync(0, "utf8"));
    if (typeof notes !== "string" || !notes.trim()) fail("the release has no notes");
    if (!fits(notes)) {
        const full = notes;
        notes = full.replace(commit, " ($1)");
        if (!fits(notes)) notes = full.replace(commit, "");
        if (!fits(notes)) {
            const lines = notes.split("\n"), end = "\n* and more: see every change through the link at the top";
            let size = Buffer.byteLength(end), kept = 0;
            while (size + Buffer.byteLength(lines[kept]) + 1 <= limit) size += Buffer.byteLength(lines[kept++]) + 1;
            notes = lines.slice(0, kept).join("\n") + end;
        }
    }
    writeFileSync(args[1], notes + "\n");
    console.log(`release: notes of ${Buffer.byteLength(notes)} bytes`);
    process.exit(0);
}
// A sample shares the release's stamped plugin and native libraries. Only the sample gets a game project.
if (args[0] === "--lay" || args[0] === "--lay-sample") {
    const fe = loadFrontends(root).registry.frontends.find((one) => one.id === args[1] && one.release?.enabled);
    if (!fe || !args[2]) fail(`usage: node tools/release.mjs ${args[0]} <a released frontend's id> <folder>`);
    const layout = args[0] === "--lay-sample" ? fe.release.sample : fe.release;
    if (!layout) fail(`${fe.id} has no separate sample`);
    const { targetDir, rootDir, gitignore } = layout;
    if (rootDir) {
        const listed = spawnSync("git", ["-C", join(root, rootDir), "ls-files", "-z"], { encoding: "utf8" });
        if (listed.status !== 0) fail(`git can't list ${rootDir}: ${listed.stderr || listed.error}`);
        for (const file of listed.stdout.split("\0").filter(Boolean)) {
            mkdirSync(dirname(join(args[2], file)), { recursive: true });
            copyFileSync(join(root, rootDir, file), join(args[2], file));
        }
    }
    cpSync(join(root, fe.release.sourceDir), join(args[2], targetDir), { recursive: true });
    // What goes beside the plugin, in the repository and the sample: Godot's link to a PurrNet project is an addon of its own
    for (const [from, to] of Object.entries(fe.release.with ?? {})) cpSync(join(root, from), join(args[2], to), { recursive: true });
    if (gitignore) writeFileSync(join(args[2], ".gitignore"), gitignore);
    process.exit(0);
}
const [version, folder] = args;
if (!version || !folder || args.length !== 2) fail("usage: node tools/release.mjs <version> <folder of a release's files> [--root <tree>] | --targets [--json] [--root <tree>]");
if (!/^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$/.test(version)) fail(`'${version}' isn't a version like 0.3.0 or 0.3.0-beta.2`);

const { registry } = loadFrontends(root);

// What each archive must hold for a frontend that has a built feature: its `toolchainFiles` (Godot C#'s purr-cs)
const needed = registry.frontends
    .filter((fe) => (fe.toolchainFiles ?? []).length && Object.values(fe.features ?? {}).some((f) => f.status === "done"))
    .flatMap((fe) => fe.toolchainFiles.map((path) => ({ path, frontend: fe.name })));

const archives = systems.map((host) => {
    const name = `purr-${host}.zip`;
    const file = join(folder, name);
    if (!existsSync(file)) fail(`${file} is missing; a release needs an archive for each of ${systems.join(", ")}`);
    const bytes = statSync(file).size;
    if (bytes === 0) fail(`${file} is empty`);
    const content = readFileSync(file);
    const entries = needed.length ? zipEntries(content) : new Set();
    if (!entries) fail(`${file} isn't a zip archive purr's packaging writes (cmake/package.cmake)`);
    for (const { path, frontend } of needed) {
        if (!entries.has(path)) {
            fail(`${file} has no ${path}, which ${frontend} builds with: package it again with cmake/package.cmake, which builds it`);
        }
    }
    return { host, name, bytes, sha256: createHash("sha256").update(content).digest("hex") };
});

// Stage all version-file edits in memory so multiple entries targeting the same file compose cleanly
// and any failure aborts before writing to disk.
const pendingWrites = new Map();
const pendingCopies = [];

for (const fe of registry.frontends) {
    for (const vf of fe.versionFiles || []) {
        const fullPath = join(root, vf.path);
        if (!existsSync(fullPath)) fail(`${fullPath} does not exist (registered by frontend '${fe.id}')`);
        const current = pendingWrites.has(fullPath) ? pendingWrites.get(fullPath) : readFileSync(fullPath, "utf8");
        const updated = updateVersionText(current, vf, version);
        if (!updated.ok) fail(updated.error);
        pendingWrites.set(fullPath, updated.text);
    }

    if (fe.purrJson) {
        const pjPath = join(root, fe.purrJson);
        if (!existsSync(pjPath)) fail(`${pjPath} does not exist (registered by frontend '${fe.id}')`);
        const release = JSON.parse(readFileSync(pjPath, "utf8"));
        if (!release.source) fail(`${pjPath} has no "source", the address a package downloads its archive from`);
        pendingWrites.set(pjPath, JSON.stringify({ source: release.source, archives }, null, 2) + "\n");
    }

    if (fe.nativeLibraries?.gdextension) {
        const extensionFile = join(root, fe.nativeLibraries.gdextension);
        const binDir = join(root, fe.nativeLibraries.binDir);
        const libraries = [
            ...readFileSync(extensionFile, "utf8").matchAll(/^[\w.]+\s*=\s*"res:\/\/addons\/purr\/bin\/([^"\/]+)"\s*$/gm)
        ].map((match) => match[1]);
        if (libraries.length === 0) {
            fail(`${extensionFile} lists no library in res://addons/purr/bin/`);
        }
        for (const name of libraries) {
            const file = join(folder, name);
            if (!existsSync(file)) {
                fail(`${file} is missing; a release needs every library in purr.gdextension (${libraries.join(", ")})`);
            }
            if (statSync(file).size === 0) fail(`${file} is empty`);
            pendingCopies.push({ src: file, dst: join(binDir, name), name });
        }
    }

    // Libraries by the name a build gives them, and files of the tree a package carries a copy of
    for (const [name, to] of Object.entries(fe.nativeLibraries?.files ?? {})) {
        const file = join(folder, name);
        if (!existsSync(file)) fail(`${file} is missing; a release needs it for ${to}`);
        if (statSync(file).size === 0) fail(`${file} is empty`);
        pendingCopies.push({ src: file, dst: join(root, to), name });
    }
    for (const [from, to] of Object.entries(fe.nativeLibraries?.copies ?? {})) {
        if (!existsSync(join(root, from))) fail(`${from} is missing; a release needs it for ${to}`);
        pendingCopies.push({ src: join(root, from), dst: join(root, to), name: from });
    }
}

writeFileSync(join(root, "VERSION"), version + "\n");
for (const [fullPath, text] of pendingWrites.entries()) {
    writeFileSync(fullPath, text);
}
for (const copy of pendingCopies) {
    mkdirSync(dirname(copy.dst), { recursive: true });
    copyFileSync(copy.src, copy.dst);
}

console.log(`release: ${version}`);
for (const archive of archives) console.log(`  ${archive.name}  ${archive.bytes} bytes  ${archive.sha256}`);
for (const copy of pendingCopies) console.log(`  ${copy.name}  ${statSync(copy.src).size} bytes`);
