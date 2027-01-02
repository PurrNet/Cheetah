// Exports of Godot's own making, run: godot/Demo is copied with the built addon, exported with --export-release for
// this desktop system and, from any of them, for Linux, and each player plays the match with no window. Every tick
// both have comes to the same world hash. The exports purr has no game for are refused, and Godot then fails, with an
// exit code, instead of leaving a player that has no match.
//
//   node godot/tests/export_players.mjs --godot <console executable> --addon <the built addon> --purr <purr command>
//       --templates <folder of the same Godot's export templates> --work <folder>
//       [--linux-library <purr_godot.linux.x86_64.so>] [--only <systems, like windows,android>]
//       [--android-sdk <Android SDK with build-tools> --java <JDK 17> [--device <adb serial>]]
//
// On a Mac the player is a universal app, unpacked and held to its signature, and its ticks are left in
// <work>/macos.ticks: what an Intel Mac's run of the same app is compared with, given that folder (validate.yml):
//
//   node godot/tests/export_players.mjs --played <work>
//
// The Linux player needs the addon's Linux library, in the addon's bin, named, or where
// cmake --build --preset linux-release --target purr_godot builds it, on any system. It's run on Linux, or in a container of the oldest a game of purr's
// runs on (tools/on_linux.mjs).
//
// With an Android SDK and a JDK, the demo is exported for Android too, by an editor with settings of its own: the APK has
// the addon's library and the match for both CPUs, and the permission to use the network, which the preset doesn't ask
// for. It needs the addon's Android libraries, in the addon's bin or where the android-package presets build purr_godot,
// and a purr that has those presets' parts. On a device (an emulator's is emulator-5554) the player plays the match, its
// ticks are held to the others', and it opens a room at a relay of the test's, which has to hear TLS begin: Android's is
// Java's, which the game has only when Java loaded it.
//
// Then what a game has for Godot's own multiplayer (CheetahMultiplayerPeer), in exports of its own: peer_cases.gd, and two
// players in one match, whose guest is the device's too, where there is one (exported_rpc.gd).

import { spawn, spawnSync } from "node:child_process";
import { createServer } from "node:net";
import { copyFileSync, cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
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
const play = (starts, seconds = 90) => spawnSync(starts, ["--headless"], { encoding: "utf8", windowsHide: true, timeout: seconds * 1000, env: { ...process.env, PURR_HIDDEN: "1" } });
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

const here = { win32: "windows", linux: "linux", darwin: "macos" }[process.platform];
const wanted = options.only?.split(",") ?? [...new Set([here, "linux"]), ...(options["android-sdk"] ? ["android"] : [])];
const android = wanted.includes("android");
if (android) for (const needed of ["android-sdk", "java"]) {
    if (!options[needed]) fail(`--${needed} is missing, which an Android export needs: see the top of godot/tests/export_players.mjs`);
    options[needed] = resolve(options[needed]);
}

// The project's copy, with the addon, the autoload that plays and the presets
const project = join(options.work, "project"), out = join(options.work, "out");
rmSync(options.work, { recursive: true, force: true });
cpSync(join(tests, "..", "Demo"), project, { recursive: true, filter: (path) => !/[\\/](\.godot|addons)$/.test(path) });
cpSync(options.addon, join(project, "addons", "purr"), { recursive: true });
const libraries = join(project, "addons", "purr", "bin");
const library = join(libraries, "purr_godot.linux.x86_64.so");
const built = resolve(options["linux-library"] ?? join(tests, "../../build/linux-release/godot/extension/purr_godot.linux.x86_64.so"));
if (existsSync(built)) copyFileSync(built, library);
const ANDROID_CPUS = { "arm64-v8a": "arm64", "x86_64": "x86_64" };
if (android) for (const cpu of Object.values(ANDROID_CPUS)) {
    const name = `libpurr_godot.android.${cpu}.so`, from = join(tests, `../../build/android-package-${cpu}/godot/extension`, name);
    if (!existsSync(join(libraries, name)) && existsSync(from)) copyFileSync(from, join(libraries, name));
    if (!existsSync(join(libraries, name))) fail(`the addon has no ${name}: build it (cmake --preset android-package-${cpu}, cmake --build --preset android-package-${cpu} --target purr_platform purr_godot)`);
}
if (wanted.includes("linux") && !existsSync(library)) fail("the addon has no Linux library: build it (cmake --preset linux-release, cmake --build --preset linux-release --target purr_godot) and give it with --linux-library");
mkdirSync(join(project, "tests"));
for (const [from, to] of [["exported_match.gd", "exported_match.gd"], ["exported_rpc.gd", "exported_rpc.gd"], ["peer_game.gd", "tests/peer_game.gd"]]) copyFileSync(join(tests, from), join(project, to));
const settings = join(project, "project.godot");
writeFileSync(settings, readFileSync(settings, "utf8").replace(/\[autoload\]\r?\n/, '$&\nExportedMatch="*res://exported_match.gd"\nExportedRpc="*res://exported_rpc.gd"\n'));
// No Consensus rooms, or the export asks for a PurrNet project to be linked
writeFileSync(settings, readFileSync(settings, "utf8").replace(/\[cheetah\]\r?\n/, "$&\nhosting_mode=0\n"));
// What Godot asks of a project before an Android export or a universal Mac one. An emulator has no GPU of its own, and
// Vulkan without one leaves the match no time (exported_match.gd has nothing drawn either)
const rendering = "\n[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\nrenderer/rendering_method.mobile=\"gl_compatibility\"\n";
if (process.platform === "darwin" || android) writeFileSync(settings, readFileSync(settings, "utf8") + rendering);
// Godot faults on an extension it finds in the middle of its first import
mkdirSync(join(project, ".godot"));
writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");

const systems = {
    windows: { platform: "Windows Desktop", template: "windows_release_x86_64.exe", program: "game.exe" },
    linux: { platform: "Linux", template: "linux_release.x86_64", program: "game.x86_64" },
    macos: { platform: "macOS", template: "macos.zip", program: "game.zip" },
    android: { platform: "Android", template: "android_release.apk", program: "game.apk" },
};
const presets = wanted.map((system) => ({ name: system, system, cpu: system === "macos" ? "universal" : "x86_64" }));
const rpc = presets.map((p) => ({ ...p, name: `${p.name}-rpc`, feature: "rpc" }));
const APP = "dev.purrnet.exports";
const refused = [
    { name: "other-cpu", system: here === "macos" ? "linux" : here, cpu: "arm64", says: /Architecture to x86_64/ },
    ...(here === "windows" ? [] : [{ name: "other-system", system: "windows", cpu: "x86_64", says: /Export it on a Windows machine/ }]),
    // Both of Godot's ways to make an app: from its template APK, and by Gradle
    ...(android ? [false, true].map((gradle) => ({ name: gradle ? "old-phones-gradle" : "old-phones", system: "android", cpu: "x86_64", old: true, gradle,
        says: /Purr: this Android export has no supported architecture[^]*this export has no match, see the Purr error above/ })) : []),
];
// Godot looks at its template's CPU before the plugins run: this one's, which is never run, says ARM64 in its header
const otherCpu = join(options.work, "arm64-template");
const header = readFileSync(join(options.templates, systems[refused[0].system].template));
if (refused[0].system === "windows") header.writeUInt16LE(0xaa64, header.readUInt32LE(0x3c) + 4);
else header.writeUInt16LE(183, 18);
writeFileSync(otherCpu, header);
refused[0].template = otherCpu;
const presetsOf = (all) => all.map((p, i) => `[preset.${i}]
name="${p.name}"
platform="${systems[p.system].platform}"
runnable=false
custom_features="${p.feature ?? ""}"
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
package/unique_name="${APP}"
gradle_build/use_gradle_build=${!!p.gradle}
architectures/armeabi-v7a=${!!p.old}
architectures/arm64-v8a=${!p.old}
architectures/x86=false
architectures/x86_64=${!p.old}
`).join("\n");
writeFileSync(join(project, "export_presets.cfg"), presetsOf([...presets, ...rpc, ...refused]));

// What an Android export signs with, and the SDK and the JDK, which Godot takes from the environment where its editor
// settings are new: this test's are, so the ones of whoever runs it stay as they are
const androids = {};
if (android) {
    const key = join(options.work, "release.keystore"), settings = join(options.work, "config");
    mkdirSync(settings);
    const made = spawnSync(join(options.java, "bin", "keytool"), ["-genkeypair", "-keystore", key, "-storepass", "exports", "-keypass", "exports", "-alias", "exports",
        "-keyalg", "RSA", "-validity", "2", "-dname", "CN=Purr's tests"], { encoding: "utf8", windowsHide: true });
    if (made.status !== 0) fail(`keytool made no key to sign with (${made.status}):\n${made.stdout}${made.stderr}${made.error ?? ""}`);
    Object.assign(androids, { JAVA_HOME: options.java, ANDROID_HOME: options["android-sdk"], APPDATA: settings, XDG_CONFIG_HOME: settings, XDG_DATA_HOME: settings,
        GODOT_ANDROID_KEYSTORE_RELEASE_PATH: key, GODOT_ANDROID_KEYSTORE_RELEASE_USER: "exports", GODOT_ANDROID_KEYSTORE_RELEASE_PASSWORD: "exports" });
}

function godot(args, seconds, at = project, env = {}) {
    const run = spawnSync(options.godot, ["--headless", "--path", at, ...args], { encoding: "utf8", windowsHide: true,
        timeout: seconds * 1000, maxBuffer: 64 * 1024 * 1024, env: { ...process.env, ...androids, PURR: options.purr, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", ...env } });
    return { code: run.status, said: `${run.stdout}${run.stderr}${run.error ?? ""}` };
}

const imported = godot(["--import"], 240);
if (imported.code !== 0) fail(`the project's import failed (${imported.code}):\n${imported.said}`);

if (android) {
    // What Godot looks for before it begins an export by Gradle, which the refused one never gets to run
    const gradle = join(project, "android");
    mkdirSync(join(gradle, "build"), { recursive: true });
    writeFileSync(join(gradle, "build", ".gdignore"), "");
    writeFileSync(join(gradle, "build", "build.gradle"), "");
    writeFileSync(join(gradle, ".build_version"), `${/^\d[\d.]*\.[a-z]+\d*(\.mono)?/.exec(godot(["--version"], 60).said)[0]}\n`);
}

const program = (p) => join(out, p.name, systems[p.system].program);

// A Mac's export is a zip with its app: unpacked, its signature read as macOS does, and every library in it for both CPUs
function unpackedMac(p, match = true) {
    const at = join(out, p.name, "app");
    const run = (command, args) => {
        const { status, stdout, stderr, error } = spawnSync(command, args, { encoding: "utf8" });
        if (status !== 0) fail(`the ${p.name} export: ${command} ${args.join(" ")} said (${status}):\n${stdout}${stderr}${error ?? ""}`);
    };
    run("ditto", ["-x", "-k", program(p), at]);
    const { app, starts } = macProgram(at);
    const files = readdirSync(app, { recursive: true, withFileTypes: true }).filter((e) => e.isFile()).map((e) => join(e.parentPath, e.name));
    const plain = files.filter((file) => file.endsWith(".json"));
    if (plain.length) fail(`the ${p.name} export has a file anyone can read the game's names in: ${plain.join(", ")}`);
    const libraries = files.filter((file) => file.endsWith(".dylib"));
    for (const name of [...(match ? ["game.dylib", "libpurr_embed.dylib"] : []), "purr_godot.macos.dylib"]) {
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

// What the APK has: the addon's library and the match for each CPU, and the permission the preset leaves off
function checkAndroid(apk) {
    const tools = join(options["android-sdk"], "build-tools");
    const aapt = join(tools, readdirSync(tools).sort((a, b) => a.localeCompare(b, "en", { numeric: true })).at(-1), "aapt");
    const says = (...args) => {
        const { status, stdout, stderr, error } = spawnSync(aapt, args, { encoding: "utf8", windowsHide: true, maxBuffer: 64 * 1024 * 1024 });
        if (status !== 0) fail(`aapt ${args.join(" ")} said (${status}):\n${stdout}${stderr}${error ?? ""}`);
        return stdout;
    };
    const files = says("list", apk).split(/\r?\n/);
    for (const [abi, cpu] of Object.entries(ANDROID_CPUS)) for (const name of [`libpurr_godot.android.${cpu}.so`, "libpurr_game.so"]) {
        const has = files.filter((file) => file === `lib/${abi}/${name}`).length;
        if (has !== 1) fail(`the Android export has lib/${abi}/${name} ${has} times, not once:\n${files.filter((file) => file.startsWith("lib/")).join("\n")}`);
    }
    const permissions = says("dump", "permissions", apk);
    if (!permissions.includes("android.permission.INTERNET")) fail(`the Android export may not use the network, so its game can open and join no match:\n${permissions}`);
}

const adb = (...args) => {
    const { status, stdout, stderr, error } = spawnSync(join(options["android-sdk"], "platform-tools", "adb"), ["-s", options.device, ...args],
        { encoding: "utf8", windowsHide: true, timeout: 180000, maxBuffer: 64 * 1024 * 1024 });
    if (status !== 0) fail(`adb ${args.join(" ")} said (${status}):\n${stdout}${stderr}${error ?? ""}`);
    return stdout;
};
// Starts the APK on the device, and is what its log said once `over` holds of it, or the time is up
async function saidByAndroid(apk, seconds, over) {
    adb("shell", `pm uninstall ${APP} || true`);   // One of a run cut short, signed with that run's key
    adb("install", apk);
    adb("logcat", "-c");
    adb("shell", "am", "start", "-W", "-n", adb("shell", "cmd", "package", "resolve-activity", "--brief", APP).trim().split(/\r?\n/).at(-1));
    let said = "";
    for (const end = Date.now() + seconds * 1000; Date.now() < end && !over(said);) {
        await sleep(500);
        said = adb("logcat", "-d", "-v", "raw", "-s", "godot:*", "AndroidRuntime:E", "DEBUG:F");
    }
    adb("uninstall", APP);
    return said;
}

// Plays the APK on the device, to the end of what exported_match.gd says there and the room it opens: its relay is this
// machine's, by adb, and hears the first bytes of TLS (a handshake's record, 22, of version 3)
async function playAndroid(apk) {
    const RELAY = 47801;   // exported_match.gd's
    let heard;
    const relay = createServer((socket) => socket.on("error", () => {}).once("data", (bytes) => { heard ??= bytes; socket.destroy(); }));
    await new Promise((ready) => relay.listen(0, "127.0.0.1", ready));
    adb("reverse", `tcp:${RELAY}`, `tcp:${relay.address().port}`);
    const said = await saidByAndroid(apk, 120, (said) => /FAIL: /.test(said) || (heard && /#played on Android/.test(said)));
    adb("reverse", "--remove", `tcp:${RELAY}`);
    relay.close();
    if (!/#played on Android/.test(said)) fail(`the android player didn't play:\n${said}`);
    if (heard?.[0] !== 22 || heard[1] !== 3) fail(`the android player's room began no TLS with its relay, which heard ${heard ? heard.subarray(0, 16).toString("hex") : "nothing"}:\n${said}`);
    return ticksOf(said);
}
const exported = (p, at = project) => {
    mkdirSync(join(out, p.name, "purr"), { recursive: true });
    writeFileSync(join(out, p.name, "purr", "godot.json"), "{}"); // As an export by an older addon left it: gone after this one
    return godot(["--export-release", p.name, program(p)], 600, at);
};

const played = {};
for (const p of presets) {
    const { code, said } = exported(p);
    if (code !== 0 || !existsSync(program(p))) fail(`the ${p.name} export failed (${code}):\n${said}`);
    if (/Purr: /.test(said)) fail(`the ${p.name} export said something of Purr's:\n${said}`);
    if (p.system === "android") {
        checkAndroid(program(p));
        if (options.device) played.android = await playAndroid(program(p));
        console.log(`godot exports: the android player ${options.device ? `played ${played.android.size} ticks and began TLS` : "wasn't run: no --device"}`);
        continue;
    }
    const starts = p.system === "macos" ? unpackedMac(p) : program(p);
    const game = join(out, p.name, "purr", p.system === "windows" ? "game.dll" : "game.so");
    if (p.system !== "macos" && !existsSync(game)) fail(`the ${p.name} export has no match: ${game} isn't there`);
    // The game's names and code are in its pack, and not in a file anyone can open. `exported` put an old one there
    const plain = p.system === "macos" ? [] : readdirSync(dirname(game)).filter((name) => name.endsWith(".json"));
    if (plain.length) fail(`the ${p.name} export has ${plain.join(", ")} beside its game`);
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
const [one, ...others] = Object.entries(played);
for (const other of others) same(one[1], other[1], `the ${one[0]} and the ${other[0]} players' matches`);

const gradles = () => readFileSync(join(project, "export_presets.cfg"), "utf8").match(/use_gradle_build=\w+/g).join();
const before = gradles();
for (const p of refused) {
    const { code, said } = exported(p);
    if (!p.says.test(said)) fail(`the ${p.name} export should say ${p.says}, and said:\n${said}`);
    if (code === 0) fail(`the ${p.name} export was refused, and Godot's exit code is 0: a build machine takes it for done\n${said}`);
    if (p.system === "android" && existsSync(program(p))) fail(`the ${p.name} export was refused, and left an app with no match: ${program(p)}`);
    if (/no match/.test(readFileSync(join(project, "export_presets.cfg"), "utf8")) || gradles() !== before) fail(`the refused ${p.name} export stayed in the project's export_presets.cfg`);
    console.log(`godot exports: the ${p.name} export is refused, with exit code ${code}`);
}

// In one session of the editor an export that's refused, and one that ends before Godot takes its files (its folder isn't
// there), leave nothing in the next: the last, for Android, has its match, once
if (android) {
    const plugin = join(project, "addons", "exports_in_turn"), apk = join(out, "in-turn.apk"), nowhere = join(out, "nowhere", "game");
    mkdirSync(plugin);
    copyFileSync(join(tests, "exports_in_turn.gd"), join(plugin, "exports_in_turn.gd"));
    writeFileSync(join(plugin, "plugin.cfg"), '[plugin]\n\nname="Exports in turn"\ndescription=""\nauthor=""\nversion="1"\nscript="exports_in_turn.gd"\n');
    writeFileSync(settings, readFileSync(settings, "utf8").replace('"res://addons/purr/plugin.cfg"', '$&, "res://addons/exports_in_turn/plugin.cfg"'));
    const turns = [["old-phones", join(out, "in-turn-old.apk")], [presets[0].name, nowhere], ["android", `${nowhere}.apk`], ["android", apk]];
    const { code, said } = godot(["--editor"], 900, project, { PURR_TEST_EXPORTS: turns.map((turn) => turn.join("\t")).join("\n") });
    const went = [...said.matchAll(/^#exported (\S+): (.*?)\r?$/gm)];
    if (code !== 0 || went.length !== turns.length || went.some((one, i) => one[1] !== turns[i][0] || (one[2] === "OK") !== (i === turns.length - 1))) {
        fail(`only the last of ${turns.length} exports in one session should be made (${code}):\n${said}`);
    }
    checkAndroid(apk);
    console.log(`godot exports: an Android export after ${turns.length - 1} that weren't made has its match`);
}

// The players of `all`, exported from the project at `at`: how each starts here, or its APK
function playersOf(all, at) {
    writeFileSync(join(at, "export_presets.cfg"), presetsOf(all));
    return all.filter((p) => p.system === here || (p.system === "android" && options.device)).map((p) => {
        const { code, said } = exported(p, at);
        if (code !== 0 || !existsSync(program(p))) fail(`the ${p.name} export failed (${code}):\n${said}`);
        return { ...p, starts: p.system === "macos" ? unpackedMac(p, false) : program(p) };
    });
}

// Godot's own multiplayer, all of peer_cases.gd, in a game with nothing else in it
const peers = join(options.work, "peers");
for (const folder of ["addons", "tests", ".godot"]) mkdirSync(join(peers, folder), { recursive: true });
cpSync(join(project, "addons", "purr"), join(peers, "addons", "purr"), { recursive: true });
copyFileSync(join(tests, "peer_game.gd"), join(peers, "tests", "peer_game.gd"));
// An exported game takes no --script: the cases are its main loop, by a name, and say how they went as they end
writeFileSync(join(peers, "tests", "peer_cases.gd"), readFileSync(join(tests, "peer_cases.gd"), "utf8").replace("extends SceneTree", "class_name PeerCases\nextends SceneTree").trimEnd()
    + "\n\n\nfunc _finalize() -> void:\n\tprint(\"#peer cases: %d failed\" % failures)\n");
writeFileSync(join(peers, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
writeFileSync(join(peers, "none.tscn"), '[gd_scene format=3]\n\n[node name="None" type="Node"]\n');
writeFileSync(join(peers, "project.godot"), `config_version=5\n\n[application]\n\nconfig/name="Peers"\nrun/main_scene="res://none.tscn"\nrun/main_loop_type="PeerCases"\nrun/max_fps=60\n${rendering}`);
const again = godot(["--import"], 240, peers);
if (again.code !== 0) fail(`the import of the peers' project failed (${again.code}):\n${again.said}`);
for (const p of playersOf(presets.map((p) => ({ ...p, name: `${p.name}-peers` })), peers)) {
    const over = /#peer cases: (\d+) failed/;
    const run = p.system === "android" ? { stdout: await saidByAndroid(p.starts, 180, (said) => over.test(said)), stderr: "" } : play(p.starts, 180);
    const said = `${run.stdout}${run.stderr}${run.error ?? ""}`, held = said.match(/^ok: /gm)?.length ?? 0;
    if (over.exec(said)?.[1] !== "0" || held < 40 || /SCRIPT ERROR/.test(said)) fail(`Godot's own multiplayer on ${p.system} (${held} cases held):\n${said}`);
    console.log(`godot exports: ${held} cases of Godot's own multiplayer hold in the ${p.system} player`);
}

// And two players in one match, a host here and a guest of each system's
const rpcs = playersOf(rpc, project), hosts = rpcs.find((p) => p.system === here);
for (const guest of hosts ? rpcs : []) {
    let said = "";
    const env = { ...process.env, PURR_HIDDEN: "1" };
    const host = spawn(hosts.starts, ["--headless"], { windowsHide: true, env: { ...env, RPC_ROLE: "host" } });
    const left = new Promise((over) => host.on("close", over));
    for (const from of [host.stdout, host.stderr]) from.setEncoding("utf8").on("data", (text) => said += text);
    for (const end = Date.now() + 60000; Date.now() < end && !/#rpc /.test(said);) await sleep(200);
    let heard = "";
    if (guest.system === "android") heard = await saidByAndroid(guest.starts, 120, (said) => /#rpc (ok|FAIL)/.test(said));
    else {
        const child = spawn(guest.starts, ["--headless"], { windowsHide: true, env });
        for (const from of [child.stdout, child.stderr]) from.setEncoding("utf8").on("data", (text) => heard += text);
        await new Promise((over) => child.on("close", over));
    }
    const late = setTimeout(() => host.kill(), 60000);
    await left;
    clearTimeout(late);
    if (!/#rpc ok/.test(heard) || !/#rpc ok/.test(said) || /SCRIPT ERROR/.test(heard + said)) fail(`Godot's own multiplayer between two players, the guest on ${guest.system}:\n${heard}\n--- the host:\n${said}`);
    console.log(`godot exports: ${/#rpc ok: (.*)/.exec(heard)[1]}`);
}
