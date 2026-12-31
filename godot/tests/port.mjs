// Make Simulated (Project > Tools, and res://addons/purr/build/port.gd from a terminal), on ordinary Godot scripts:
//   - port/game, a whole game in Godot's own way: played, made simulated with nothing left to do by hand, built, and
//     played by the same keys to the same end
//   - port/cases, scripts that need more: what is said of them is port/expected.txt, whole
//
//   node godot/tests/port.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder> [--write]
//     (--write: port/expected.txt is what came out)
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" },
    write: { type: "boolean" } } });
const said = "godot port";
for (const needed of ["godot", "addon", "work", "purr"]) if (!values[needed]) throw new Error(`${said}: --${needed} is needed`);
const work = resolve(values.work), here = fileURLToPath(new URL("port/", import.meta.url));
const env = { ...process.env, PURR: resolve(values.purr), PURR_TOOLCHAINS: join(work, "toolchains") };

function check(right, what, more = "") {
    if (!right) {
        console.error(`${said}: FAILED: ${what}\n${more}`);
        process.exit(1);
    }
    console.log(`${said}: ${what}`);
}

function made(name, from) {
    const project = join(work, name);
    rmSync(project, { recursive: true, force: true });
    mkdirSync(project, { recursive: true });
    cpSync(resolve(values.addon), join(project, "addons/purr"), { recursive: true });
    cpSync(join(here, from), project, { recursive: true });
    godot(project, ["--import"], 120);
    return project;
}

function godot(project, args, seconds) {
    const ran = spawnSync(values.godot, ["--headless", "--path", project, ...args], { encoding: "utf8", env, timeout: seconds * 1000, windowsHide: true });
    return { code: ran.status, out: ran.stdout.replaceAll("\r\n", "\n"), all: `${ran.stdout}${ran.stderr}` };
}
const port = (project, ...args) => godot(project, ["--script", "res://addons/purr/build/port.gd", "--", ...args], 60);
const scripts = (project) => Object.fromEntries(readdirSync(project).filter((name) => name.endsWith(".gd")).map((name) => [name, readFileSync(join(project, name), "utf8")]));

// A game in Godot's own way
const game = made("game", "game");
cpSync(new URL("test_kit.gd", import.meta.url), join(game, "test_kit.gd"));
cpSync(new URL("build_game.gd", import.meta.url), join(game, "build_game.gd"));
const plays = () => godot(game, ["--script", "res://play.gd"], 90);
const plain = plays();
check(plain.code === 0, "the game plays as it was written", plain.all);
const before = scripts(game);
const shown = port(game, "player.gd", "shot.gd", "coin.gd");
check(shown.code === 3, "all of it has a fix, and nothing is left", shown.all);
check(JSON.stringify(scripts(game)) === JSON.stringify(before), "nothing is written without --write");
const written = port(game, "player.gd", "shot.gd", "coin.gd", "--write");
const after = scripts(game);
check(written.code === 3 && ["player.gd", "shot.gd", "coin.gd", "pickup.gd"].every((name) => after[name] !== before[name]), "written, with the script the coin extends", written.all);
check(Object.keys(before).every((name) => after[name] === before[name] || ["player.gd", "shot.gd", "coin.gd", "pickup.gd"].includes(name)), "no other script changed");
const again = port(game, ".");
check(again.code === 0 && !again.out.includes("+ "), "asked again of the whole project, nothing changes", again.all);
godot(game, ["--import"], 120);
const built = godot(game, ["--script", "res://build_game.gd"], 300);
check(built.code === 0 && !/SCRIPT ERROR|Parse Error/.test(built.all), "the match is built of it", `${built.all}\n${Object.values(after).join("\n")}`);
const played = plays();
const end = (ran) => ran.out.match(/^ok: .*/m)?.[0];
check(played.code === 0 && !/SCRIPT ERROR/.test(played.all) && end(played) === end(plain), `the same keys end it the same way: ${end(played)}`, `${end(plain)}\n${played.all}`);

// What is said of scripts that need more
const cases = made("cases", "cases");
const ran = [port(cases, "player.gd", "coin.gd", "trap.gd", "gate.gd", "mover.gd", "walker.gd", "roamer.gd", "strider.gd", "leaper.gd", "vault.gd"), port(cases, "enemy.gd", "miner.gd")];   // (3D, and 2D)
const all = { code: Math.min(...ran.map((r) => r.code)), all: ran.map((r) => r.all).join("") };
const text = ran.map((r) => r.out.slice(r.out.indexOf("res://"))).join("\n"), expected = join(here, "expected.txt");
if (values.write) writeFileSync(expected, text);
check(all.code === 4 && !/SCRIPT ERROR/.test(all.all) && text === readFileSync(expected, "utf8").replaceAll("\r\n", "\n"), "what needs more is said as expected.txt has it", all.all);
// The page's own example: what it shows is what comes out
const page = readFileSync(new URL("../../docs/pages/porting.md", import.meta.url), "utf8").replaceAll("\r\n", "\n");
const [was, is] = [...page.matchAll(/```gdscript godot.*\n([^]*?)```/g)].map((found) => found[1]);
writeFileSync(join(cases, "runner.gd"), was);
const paged = port(cases, "runner.gd", "--write");
check(paged.code === 3 && readFileSync(join(cases, "runner.gd"), "utf8") === is, "the page's example comes out as the page shows it", `${paged.all}\n${readFileSync(join(cases, "runner.gd"), "utf8")}`);

const mistaken = port(cases, "none.gd");
check(mistaken.code === 2 && /there is no none\.gd/.test(mistaken.all), "a script that isn't there is told", mistaken.all);
console.log(`ok: ${said}`);
