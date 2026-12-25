// What someone new does to share their first game (docs/getting-started.md, then docs/share-link.md), against the internet:
// a Web preset with nothing changed in it, the export, publish-game.mjs, then two browsers. The first presses the menu's
// Host, the second opens the link with that room in it, and each must see both cubes. It publishes a temporary game to
// purrnet.dev and uses its relay, so CTest doesn't run it.
//
//   node godot/tests/share_live.mjs --godot <Godot console executable, not the .NET one> --addon <the released addon>
//       --templates <folder of its export templates> --work <folder> [--purr <purr>] [--browser <chrome or edge>] [--publish <publish-game.mjs>]
import { execFileSync, spawnSync } from "node:child_process";
import { existsSync, mkdirSync, rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { resolveBrowser } from "../../web/tests/browser.mjs";
import { openPage } from "../../web/tests/live_page.mjs";
import { firstGame, webPreset } from "./first_project.mjs";

const { values } = parseArgs({ options: Object.fromEntries(["godot", "addon", "templates", "work", "purr", "browser", "publish"].map((name) => [name, { type: "string" }])) });
const here = dirname(fileURLToPath(import.meta.url));
function fail(message) {
    console.error(`godot share: FAILED: ${message}`);
    process.exit(1);
}
for (const needed of ["godot", "addon", "templates", "work"]) if (!values[needed]) fail(`--${needed} is needed`);
const work = resolve(values.work), project = join(work, "project"), out = join(work, "web");
firstGame(project, resolve(values.addon), fail);
webPreset(project, resolve(values.templates));
const env = { ...process.env, PURR_HIDDEN: "1", ...(values.purr ? { PURR: resolve(values.purr) } : {}) };
function godot(what, args, seconds) {
    const at = Date.now();
    const ran = spawnSync(values.godot, ["--headless", "--path", project, ...args], { env, encoding: "utf8", windowsHide: true, timeout: seconds * 1000, maxBuffer: 1 << 26 });
    const said = `${ran.stdout}${ran.stderr}`;
    if (ran.status !== 0) fail(`${what} (${ran.status ?? ran.error?.message}):\n${said.slice(-5000)}`);
    console.log(`godot share: ${what} (${((Date.now() - at) / 1000).toFixed(1)} s)`);
    for (const line of said.split("\n")) if (/ERROR|WARNING/.test(line)) console.log(`   ${line.trim()}`);
}
godot("imported", ["--import"], 170);
rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });
godot("exported for the web", ["--export-release", "Web"], 600);
if (!existsSync(join(out, "index.html"))) fail("the export left no index.html");

const said = execFileSync(process.execPath, [values.publish ?? join(here, "../../web/packages/create-purr/template-common/publish-game.mjs"), out, "--title", "First game"], { encoding: "utf8" });
const link = /https:\/\/[a-z0-9]+\.purrgames\.dev\//.exec(said)?.[0] ?? fail(`no link:\n${said}`);
console.log(`godot share: ${link}`);

// What the match's program says of itself (purr/embed.h's purr_embed_status): the page has only a canvas
const status = `(() => { const b = window.Purr?.host?.status()?.slice(); if (!b) return null;
    const v = new DataView(b.buffer);
    const text = (from, size) => new TextDecoder().decode(b.subarray(from, from + size)).split("\\0")[0];
    return { state: v.getUint32(0, true), player: v.getUint32(8, true), room: text(60, 64), message: text(124, 256) }; })()`;
const exe = resolveBrowser(values.browser);
const pages = await Promise.all(["host", "guest"].map((who) => openPage(exe, work, `godot-${who}`)));
const [host, guest] = pages;
try {
    await host.play(link);
    await host.until("the game runs", `(${status})?.state === 2`, 60);
    await host.shot(join(work, "alone.png"));
    await host.clickAt(30, 82); // The menu's Host
    const room = await host.until("a room", `(s => /^[0-9A-Z]{6}$/.test(s?.room) && s.room)(${status})`, 30, `(${status})?.message`);
    console.log(`godot share: a room, ${room}`);
    await guest.play(`${link}?join=${room}`);
    await guest.until("the guest is in it", `(s => s?.state === 2 && s.room === "${room}")(${status})`, 60, `(${status})?.message`);
    await new Promise((done) => setTimeout(done, 2000));
    await host.shot(join(work, "host.png"));
    await guest.shot(join(work, "guest.png"));
    console.log(`godot share: both are in ${room}. See ${join(work, "host.png")} and guest.png: each has two cubes`);
} catch (error) {
    await Promise.all(pages.map((page, i) => page.shot(join(work, `failed-${i}.png`)).catch(() => {})));
    console.error(`godot share: FAILED: ${error.message}`);
    process.exitCode = 1;
} finally {
    await Promise.all(pages.map((page) => page.close()));
}
