// Exports of Godot's own making, run: godot/Demo is copied with the built addon, exported with --export-release for
// this desktop system and, from any of them, for Linux, and each player plays the match with no window. Every tick
// both have comes to the same world hash. The exports purr has no game for are refused, and Godot then fails, with an
// exit code, instead of leaving a player that has no match.
//
//   node godot/tests/export_players.mjs --godot <console executable> --addon <the built addon> --purr <purr command>
//       --templates <folder of the same Godot's export templates> --work <folder>
//       [--linux-library <purr_godot.linux.x86_64.so>]
//
// On a Mac the player is a universal app, unpacked and held to its signature, and its ticks are left in
// <work>/macos.ticks: what an Intel Mac's run of the same app is compared with, given that folder (validate.yml):
//
//   node godot/tests/export_players.mjs --played <work>
//
// The Linux player needs the addon's Linux library, in the addon's bin, named, or where
// cmake --build --preset linux-release --target purr_godot builds it, on any system. It's run on Linux, or in a container of the oldest a game of purr's
// runs on (tools/on_linux.mjs).

import { spawnSync } from "node:child_process";
import { copyFileSync, cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { askedTooMuch } from "../../tools/oldest_systems.mjs";
import { noLinux, OLDEST_LINUX, runOnLinux } from "../../tools/on_linux.mjs";

const tests = dirname(fileURLToPath(import.meta.url));
const options = {};
for (let i = 2; i < process.argv.length; i += 2) options[process.argv[i].replace(/^--/, "")] = process.argv[i + 1];
const fail = (why) => { console.error(`godot exports: ${why}`); process.exit(1); };
const ticksOf = (said) => new Map([...said.matchAll(/#tick (\d+) (\S+)/g)].map((m) => [Number(m[1]), m[2]]));
// The ticks both matches have come to the same world hash
function same(one, two, what) {
    const both = [...one.keys()].filter((tick) => two.has(tick));
    const differs = both.find((tick) => one.get(tick) !== two.get(tick));
    if (both.length < 100 || differs !== undefined) fail(`${what} differ at tick ${differs} (of ${both.length} both have): ${one.get(differs)} and ${two.get(differs)}`);
    console.log(`godot exports: ${both.length} ticks have the same world hash in both, the last ${one.get(both.at(-1))}`);
}
const macProgram = (at) => {
    const app = readdirSync(at).find((name) => name.endsWith(".app")) ?? fail(`${at} has no app in it`);
    const programs = join(at, app, "Contents", "MacOS");
    return { app: join(at, app), starts: join(programs, readdirSync(programs)[0]) };
};
const play = (starts) => spawnSync(starts, ["--headless"], { encoding: "utf8", windowsHide: true, timeout: 90000, env: { ...process.env, PURR_HIDDEN: "1" } });
if (options.played) {
    const run = play(macProgram(join(resolve(options.played), "out", "macos", "app")).starts);
    if (run.status !== 0 || !/#played on/.test(run.stdout)) fail(`the player didn't play on ${process.arch} (${run.status}):\n${run.stdout}${run.stderr}${run.error ?? ""}`);
    same(ticksOf(readFileSync(join(resolve(options.played), "macos.ticks"), "utf8")), ticksOf(run.stdout), `the other Mac's match and ${process.arch}'s`);
    process.exit(0);
}
for (const needed of ["godot", "addon", "purr", "templates", "work"]) {
    if (!options[needed]) fail(`--${needed} is missing: see the top of godot/tests/export_players.mjs`);
    options[needed] = resolve(options[needed]);
    if (needed !== "work" && !existsSync(options[needed])) fail(`--${needed} names ${options[needed]}, which isn't there`);
}

// The project's copy, with the addon, the autoload that plays and the presets
const project = join(options.work, "project"), out = join(options.work, "out");
rmSync(options.work, { recursive: true, force: true });
cpSync(join(tests, "..", "Demo"), project, { recursive: true, filter: (path) => !/[\\/](\.godot|addons)$/.test(path) });
cpSync(options.addon, join(project, "addons", "purr"), { recursive: true });
const library = join(project, "addons", "purr", "bin", "purr_godot.linux.x86_64.so");
const built = resolve(options["linux-library"] ?? join(tests, "../../build/linux-release/godot/extension/purr_godot.linux.x86_64.so"));
if (existsSync(built)) copyFileSync(built, library);
if (!existsSync(library)) fail("the addon has no Linux library: build it (cmake --preset linux-release, cmake --build --preset linux-release --target purr_godot) and give it with --linux-library");
copyFileSync(join(tests, "exported_match.gd"), join(project, "exported_match.gd"));
const settings = join(project, "project.godot");
writeFileSync(settings, readFileSync(settings, "utf8").replace(/\[autoload\]\r?\n/, '$&\nExportedMatch="*res://exported_match.gd"\n'));
// No Consensus rooms, or the export asks for a PurrNet project to be linked
writeFileSync(settings, readFileSync(settings, "utf8").replace(/\[cheetah\]\r?\n/, "$&\nhosting_mode=0\n"));
// What Godot asks of a project before a universal Mac export
if (process.platform === "darwin") writeFileSync(settings, readFileSync(settings, "utf8") + "\n[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n");
// Godot faults on an extension it finds in the middle of its first import
mkdirSync(join(project, ".godot"));
writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");

const systems = {
    windows: { platform: "Windows Desktop", template: "windows_release_x86_64.exe", program: "game.exe" },
    linux: { platform: "Linux", template: "linux_release.x86_64", program: "game.x86_64" },
    macos: { platform: "macOS", template: "macos.zip", program: "game.zip" },
};
const here = { win32: "windows", linux: "linux", darwin: "macos" }[process.platform];
const presets = [
    ...new Set([here, "linux"])].map((system) => ({ name: system, system, cpu: system === "macos" ? "universal" : "x86_64" }));
const refused = [
    { name: "other-cpu", system: here === "macos" ? "linux" : here, cpu: "arm64", says: /Architecture to x86_64/ },
    ...(here === "windows" ? [] : [{ name: "other-system", system: "windows", cpu: "x86_64", says: /Export it on a Windows machine/ }]),
];
// Godot looks at its template's CPU before the plugins run: this one's, which is never run, says ARM64 in its header
const otherCpu = join(options.work, "arm64-template");
const header = readFileSync(join(options.templates, systems[refused[0].system].template));
if (refused[0].system === "windows") header.writeUInt16LE(0xaa64, header.readUInt32LE(0x3c) + 4);
else header.writeUInt16LE(183, 18);
writeFileSync(otherCpu, header);
refused[0].template = otherCpu;
writeFileSync(join(project, "export_presets.cfg"), [...presets, ...refused].map((p, i) => `[preset.${i}]
name="${p.name}"
platform="${systems[p.system].platform}"
runnable=false
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.${i}.options]
custom_template/release="${(p.template ?? join(options.templates, systems[p.system].template)).replaceAll("\\", "/")}"
binary_format/embed_pck=false
binary_format/architecture="${p.cpu}"
texture_format/s3tc_bptc=true
application/modify_resources=false
application/bundle_identifier="dev.purrnet.exports"
codesign/codesign=1
`).join("\n"));

function godot(args, seconds) {
    const run = spawnSync(options.godot, ["--headless", "--path", project, ...args], { encoding: "utf8", windowsHide: true,
        timeout: seconds * 1000, maxBuffer: 64 * 1024 * 1024, env: { ...process.env, PURR: options.purr, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" } });
    return { code: run.status, said: `${run.stdout}${run.stderr}${run.error ?? ""}` };
}

const imported = godot(["--import"], 240);
if (imported.code !== 0) fail(`the project's import failed (${imported.code}):\n${imported.said}`);

const program = (p) => join(out, p.name, systems[p.system].program);

// A Mac's export is a zip with its app: unpacked, its signature read as macOS does, and every library in it for both CPUs
function unpackedMac(p) {
    const at = join(out, p.name, "app");
    const run = (command, args) => {
        const { status, stdout, stderr, error } = spawnSync(command, args, { encoding: "utf8" });
        if (status !== 0) fail(`the ${p.name} export: ${command} ${args.join(" ")} said (${status}):\n${stdout}${stderr}${error ?? ""}`);
    };
    run("ditto", ["-x", "-k", program(p), at]);
    const { app, starts } = macProgram(at);
    const files = readdirSync(app, { recursive: true, withFileTypes: true }).filter((e) => e.isFile()).map((e) => join(e.parentPath, e.name));
    const libraries = files.filter((file) => file.endsWith(".dylib"));
    for (const name of ["game.dylib", "libpurr_embed.dylib", "purr_godot.macos.dylib"]) {
        if (!libraries.some((file) => basename(file) === name)) fail(`the ${p.name} export has no ${name}:\n${files.join("\n")}`);
    }
    for (const file of libraries) {
        run("lipo", [file, "-verify_arch", "arm64", "x86_64"]);
        const asks = askedTooMuch(readFileSync(file));
        if (asks.length) fail(`the ${p.name} export needs a newer system than a game does: ${file} ${asks.join(", ")}`);
    }
    run("codesign", ["--verify", "--deep", "--strict", app]);
    return starts;
}
const exported = (p) => {
    mkdirSync(join(out, p.name), { recursive: true });
    return godot(["--export-release", p.name, program(p)], 600);
};

const played = {};
for (const p of presets) {
    const { code, said } = exported(p);
    if (code !== 0 || !existsSync(program(p))) fail(`the ${p.name} export failed (${code}):\n${said}`);
    if (/Purr: /.test(said)) fail(`the ${p.name} export said something of Purr's:\n${said}`);
    const starts = p.system === "macos" ? unpackedMac(p) : program(p);
    const game = join(out, p.name, "purr", p.system === "windows" ? "game.dll" : "game.so");
    if (p.system !== "macos" && !existsSync(game)) fail(`the ${p.name} export has no match: ${game} isn't there`);
    const tooNew = p.system !== "linux" ? [] : [game, join(dirname(game), "libpurr_embed.so"), library]
        .flatMap((file) => askedTooMuch(readFileSync(file)).map((asks) => `${file} ${asks}`));
    if (tooNew.length) fail(`the ${p.name} export needs a newer system than a game does:\n${tooNew.join("\n")}`);
    if (p.system === "linux" && noLinux()) {
        console.log(`godot exports: the linux player wasn't run: ${noLinux()}`);
        continue;
    }
    // Godot 4.8's own player asks for glibc 2.34, newer than the oldest system a game of purr's runs on
    const image = p.system === "linux" && readFileSync(program(p)).includes("GLIBC_2.34") ? "debian:12" : OLDEST_LINUX;
    const run = p.system === "linux" ? runOnLinux(program(p), ["--headless"], { seconds: 90, image })
        : play(starts);
    const player = `${run.stdout}${run.stderr}${run.error ?? ""}`;
    if (run.status !== 0 || !/#played on/.test(run.stdout)) fail(`the ${p.name} player didn't play (${run.status}):\n${player}`);
    played[p.name] = ticksOf(run.stdout);
    if (played[p.name].size < 100) fail(`the ${p.name} player kept ${played[p.name].size} ticks, not over 100:\n${player}`);
    if (p.system === "macos") writeFileSync(join(options.work, "macos.ticks"), `${run.stdout.split("\n").filter((line) => line.startsWith("#tick ")).join("\n")}\n`);
    console.log(`godot exports: the ${p.name} player played ${played[p.name].size} ticks`);
}
const [one, two] = Object.values(played);
if (one && two) same(one, two, "the two players' matches");

for (const p of refused) {
    const { code, said } = exported(p);
    if (!p.says.test(said)) fail(`the ${p.name} export should say ${p.says}, and said:\n${said}`);
    if (code === 0) fail(`the ${p.name} export was refused, and Godot's exit code is 0: a build machine takes it for done\n${said}`);
    console.log(`godot exports: the ${p.name} export is refused, with exit code ${code}`);
}
