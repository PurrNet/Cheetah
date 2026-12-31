// Godot's exports for iOS, played in a simulator
import { spawn, spawnSync } from "node:child_process";
import { cpus } from "node:os";
import { copyFileSync, existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { fileURLToPath } from "node:url";
const root = resolve(dirname(fileURLToPath(import.meta.url)), "../..");

export async function onSimulator({ project, peers, work, templates, godot, hostStarts }) {
    const fail = (why) => { console.error(`ios: ${why}`); process.exit(1); };
    const run = (command, args, cwd = root) => {
        const r = spawnSync(command, args, { cwd, encoding: "utf8", maxBuffer: 256 * 1024 * 1024 });
        const said = `${r.stdout}${r.stderr}${r.error ?? ""}`;
        if (r.status !== 0) fail(`${command} ${args.join(" ").slice(0, 300)} (${r.status}):\n${said.slice(-6000)}`);
        return r.stdout;
    };
    const version = process.env.GODOT_VERSION;
    const at = join(work, "ios"); mkdirSync(at, { recursive: true });
    run("curl", ["-fsSL", "-o", join(at, "t.tpz"), `https://github.com/godotengine/godot/releases/download/${version}-stable/Godot_v${version}-stable_export_templates.tpz`]);
    run("unzip", ["-q", "-o", join(at, "t.tpz"), "templates/ios.zip", "-d", at]);
    run("cmake", ["--preset", "ios-simulator"]);
    run("cmake", ["--build", "--preset", "ios-simulator", "--target", "purr_godot"]);
    const lib = join(root, "build/ios-simulator/godot/extension/libpurr_godot.ios.arm64.a");
    const devices = JSON.parse(run("xcrun", ["simctl", "list", "devices", "available", "-j"])).devices;
    const phone = Object.entries(devices).filter(([os]) => os.includes("iOS")).flatMap(([, d]) => d).find((d) => d.name.startsWith("iPhone"));
    run("xcrun", ["simctl", "bootstatus", phone.udid, "-b"]);
    console.log(`ios: ${phone.name} is up`);
    let library = [];   // The game of the first app: one without a simulation needs its runtime too
    const app = (name, from, feature) => {
        copyFileSync(join(root, "godot/addons/purrnet/icons/purricon.png"), join(from, "icon.png"));
        const settings = join(from, "project.godot"), had = readFileSync(settings, "utf8"), has = had.replace(/\[application\]\r?\n/, (at) => `${at}\nconfig/icon="res://icon.png"\n`);
        if (has === had) fail("no [application] in project.godot");
        writeFileSync(settings, has);
        copyFileSync(lib, join(from, "addons/purr/bin/libpurr_godot.ios.arm64.a"));
        const out = join(at, name); mkdirSync(out, { recursive: true });
        writeFileSync(join(from, "export_presets.cfg"), `[preset.0]\nname="ios"\nplatform="iOS"\nrunnable=false\ncustom_features="${feature}"\nexport_filter="all_resources"\ninclude_filter=""\nexclude_filter=""\nexport_path=""\n\n[preset.0.options]\ncustom_template/release="${join(at, "templates/ios.zip")}"\narchitectures/arm64=true\napplication/app_store_team_id="ABCDE12345"\napplication/bundle_identifier="dev.purrnet.${name}"\napplication/export_project_only=true\n`);
        const { code, said } = godot(["--export-release", "ios", join(out, "game.xcodeproj")], 600, from);
        if (code !== 0 || !existsSync(join(out, "game.xcodeproj"))) fail(`the ${name} export (${code}):\n${said.slice(-6000)}`);
        console.log(`ios: ${name} exported: ${readdirSync(out).join(" ")}`);
        const flags = ["$(inherited)"];
        const purr = join(out, "Purr");
        if (existsSync(join(purr, "sources.txt"))) {
            const objects = join(at, `${name}-o`); mkdirSync(objects, { recursive: true });
            const lines = readFileSync(join(purr, "sources.txt"), "utf8").split("\n").map((l) => l.trim().split("\t"));
            const make = [], all = [];
            lines.filter((l) => l[0] === "source").forEach(([, file, options], i) => {
                const o = join(objects, `${i}.o`); all.push(o);
                make.push(`${o}:\n\t@xcrun --sdk iphonesimulator clang -target arm64-apple-ios15.0-simulator ${(options ?? "").replaceAll("@/", `${purr}/`)} -c '${join(purr, file)}' -o $@`);
            });
            writeFileSync(join(objects, "Makefile"), `all: ${all.join(" ")}\n${make.join("\n")}\n`);
            run("make", ["-s", `-j${cpus().length}`], objects);
            const game = join(objects, "libgame.a");
            run("xcrun", ["ar", "rcs", game, ...all]);
            library = ["-force_load", game, ...lines.filter((l) => l[0] === "framework").flatMap(([, f]) => ["-framework", f])];
            console.log(`ios: ${all.length} of the match's sources compiled`);
        }
        if (library.length === 0) fail(`${name} has no sources of a match`);
        flags.push(...library);
        run("xcodebuild", ["-project", join(out, "game.xcodeproj"), "-scheme", "game", "-configuration", "Release", "-sdk", "iphonesimulator", "-arch", "arm64", "-derivedDataPath", join(at, `${name}-d`),
            "CODE_SIGNING_ALLOWED=NO", "CODE_SIGNING_REQUIRED=NO", "CODE_SIGN_IDENTITY=", "EXCLUDED_ARCHS=", "ONLY_ACTIVE_ARCH=NO", `OTHER_LDFLAGS=${flags.join(" ")}`, "build"]);
        const products = join(at, `${name}-d`, "Build/Products/Release-iphonesimulator");
        const built = join(products, readdirSync(products).find((n) => n.endsWith(".app")));
        run("xcrun", ["simctl", "install", phone.udid, built]);
        console.log(`ios: ${name} is built and installed`);
    };
    const play = async (name, over, seconds) => {
        let said = "";
        const child = spawn("xcrun", ["simctl", "launch", "--console-pty", "--terminate-running-process", phone.udid, `dev.purrnet.${name}`]);
        for (const from of [child.stdout, child.stderr]) from.setEncoding("utf8").on("data", (text) => said += text);
        let ended = false; child.on("close", () => ended = true);
        for (const end = Date.now() + seconds * 1000; Date.now() < end && !over.test(said) && !ended;) await sleep(300);
        await sleep(500);
        spawnSync("xcrun", ["simctl", "terminate", phone.udid, `dev.purrnet.${name}`]);
        return said.replaceAll("\r\n", "\n");
    };
    app("rpc", project, "rpc");
    let host = "";
    const child = spawn(hostStarts, ["--headless"], { env: { ...process.env, PURR_HIDDEN: "1", RPC_ROLE: "host" } });
    for (const from of [child.stdout, child.stderr]) from.setEncoding("utf8").on("data", (text) => host += text);
    const left = new Promise((over) => child.on("close", over));
    for (const end = Date.now() + 60000; Date.now() < end && !/#rpc /.test(host);) await sleep(200);
    const guest = await play("rpc", /#rpc (ok|FAIL)/, 120);
    const late = setTimeout(() => child.kill(), 60000); await left; clearTimeout(late);
    if (!/#rpc ok/.test(guest) || !/#rpc ok/.test(host)) fail(`two players:\n${guest.slice(-6000)}\n--- host:\n${host.slice(-3000)}`);
    console.log(`ios: ${/#rpc ok: (.*)/.exec(guest)[1]}`);
    app("peers", peers, "");
    const cases = await play("peers", /#peer cases: \d+ failed/, 200);
    const held = cases.match(/^ok: /gm)?.length ?? 0;
    if (!/#peer cases: 0 failed/.test(cases)) fail(`the cases (${held} held):\n${cases.slice(-8000)}`);
    console.log(`ios: ${held} cases of Godot's own multiplayer hold in the simulator`);
}
