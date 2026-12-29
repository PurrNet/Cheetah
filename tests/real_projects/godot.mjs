// Godot's GDScript, as a developer moves a project to Cheetah: the addon copied in, the scripts' folders handed to Make
// Simulated (purr_port.gd), which writes them, and the project built as before Play (PurrBuild). A Godot with no window does
// all of it (godot/take.gd). The project's editor plugins are left out, and its autoloads are only named to the front end, so
// Godot starts none of the project's own code.

import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { run } from "../../tools/test_program.mjs";

const TAKE = "addons/purr_real_projects/take.gd";
const here = dirname(fileURLToPath(import.meta.url));

export const needs = ["godot", "godot-addon", "purr"];

export async function tools(options) {
    const env = { PURR_COMMAND: resolve(options.purr) };
    const said = await run(resolve(options.godot), ["--version"], { what: "Godot", seconds: 60 });
    if (said.why) throw new Error(said.why);
    return { godot: resolve(options.godot), addon: resolve(options["godot-addon"]), env, version: said.out.trim().split(/\s+/).at(-1) };
}

// project.godot in its sections, one text each: [["", ...], ["autoload", ...]]
const sections = (text) => text.split(/^(?=\[[^\]\n]+\]\s*$)/m).map((part) => [/^\[([^\]\n]+)\]/.exec(part)?.[1] ?? "", part]);

async function godot(tools, folder, words, seconds) {
    // Its user:// is its own: two projects of one name, and two copies of one, would share it
    const home = `${folder}.home`;
    mkdirSync(home, { recursive: true });
    const env = { ...tools.env, APPDATA: home, LOCALAPPDATA: home, XDG_DATA_HOME: home, XDG_CONFIG_HOME: home, XDG_CACHE_HOME: home };
    return run(tools.godot, ["--headless", "--path", folder, ...words], { what: `Godot ${words[0]}`, seconds, env });
}

async function take(tools, folder, asked, seconds) {
    const about = JSON.parse(readFileSync(`${folder}.autoloads.json`, "utf8"));
    writeFileSync(join(folder, "project.godot"), about.text);
    const out = resolve(`${folder}.out.json`), file = resolve(`${folder}.asked.json`);
    rmSync(out, { force: true });
    writeFileSync(file, JSON.stringify({ ...asked, out, autoloads: about.autoloads }));
    const ran = await godot(tools, folder, ["--script", `res://${TAKE}`, "--", file], seconds);
    const answer = existsSync(out) ? JSON.parse(readFileSync(out, "utf8")) : null;
    // The front end's own GDScript stopped at an error: whatever it answered, it is a fault of its own
    const faults = [...ran.out.matchAll(/^SCRIPT ERROR: (.*)\r?\n\s+at: (.*addons\/purr\/.*)$/gm)].map((found) => ({
        file: "", line: 0, code: "", severity: "error", stage: "front end", message: `${found[1].trim()} (${found[2].trim()})`,
    }));
    if (!answer) faults.push({ file: "", line: 0, code: "", severity: "error", stage: ran.late ? "hang" : "crash", message: `${asked.do}: ${ran.why ?? "it gave no answer"}` });
    return { answer, faults, out: ran.out };
}

/** `folder` made the project with the addon in it. Its scripts, and those Godot itself doesn't take. */
export const prepare = (asked) => asked.slot(() => prepared(asked));

async function prepared({ source, folder, tools }) {
    cpSync(source, folder, { recursive: true, filter: (path) => !/[\\/]\.git$/.test(path) });
    cpSync(tools.addon, join(folder, "addons/purr"), { recursive: true });
    mkdirSync(join(folder, dirname(TAKE)), { recursive: true });
    cpSync(join(here, "godot/take.gd"), join(folder, TAKE));
    const text = readFileSync(join(folder, "project.godot"), "utf8").replaceAll("\r\n", "\n"), parts = sections(text);
    const autoloads = Object.fromEntries((parts.find(([name]) => name === "autoload")?.[1] ?? "").split("\n")
        .map((line) => /^"?([^="]+)"?="(.*)"\s*$/.exec(line)).filter(Boolean).map((found) => [found[1], found[2]]));
    const kept = parts.filter(([name]) => name !== "autoload" && name !== "editor_plugins").map(([, part]) => part).join("");
    keep(folder, { text: kept, autoloads });
    writeFileSync(join(folder, "project.godot"), kept);
    await godot(tools, folder, ["--import"], 900);
    const checked = await take(tools, folder, { do: "check" }, 300);
    if (!checked.answer) throw new Error(`Godot can't look at the project: ${checked.faults.map((fault) => fault.message).join("; ")}\n${checked.out.slice(-1500)}`);
    // Why each one that didn't load didn't. No autoload is running here, so a script that names one, and those that name that
    // script, stop at "Identifier not found" after Godot took all that is written: those are its own
    const why = new Map();
    for (const [, kind, said, path] of checked.out.matchAll(/^SCRIPT ERROR: (Parse|Compile) Error: (.*)\r?\n\s+at: .*\((res:\/\/[^:]*):\d+\)/gm)) {
        const unknown = /^Identifier not found: (\w+)/.exec(said)?.[1];
        if (kind === "Parse" || unknown && !(unknown in autoloads)) why.set(path, why.get(path) ?? said);
    }
    const all = checked.answer.scripts.map(({ path, lines, compiles }) => ({ path: path.replace("res://", ""), lines, why: compiles ? "" : why.get(path) ?? "" }));
    return { scripts: all.filter((one) => !one.why).map(({ path, lines }) => ({ path, lines })), broken: all.filter((one) => one.why) };
}

const keep = (folder, about) => writeFileSync(`${folder}.autoloads.json`, JSON.stringify(about));

/** Another folder of the same project, for a run beside others */
export function copy(from, to) {
    cpSync(from, to, { recursive: true });
    cpSync(`${from}.autoloads.json`, `${to}.autoloads.json`);
}

export async function port({ folder, tools, chosen }) {
    const { answer, faults } = await take(tools, folder, { do: "port", paths: chosen.map((path) => `res://${path === "." ? "" : path}`) }, 600);
    const at = (path) => path.replace("res://", "");
    return {
        faults,
        ported: Object.entries(answer?.ported ?? {}).map(([path, why]) => ({ path: at(path), why })),
        plain: (answer?.skipped ?? []).map(({ path, why }) => ({ path: at(path), why })),
        changed: (answer?.changed ?? []).map(at),
    };
}

export async function build({ folder, tools, full }) {
    await godot(tools, folder, ["--import"], 600); // As the editor does when the scripts were written
    const { answer, faults } = await take(tools, folder, { do: "build", full }, 900);
    const problems = (answer?.said ?? []).map((said) => {
        const file = said.file.replace("res://", ""), notes = (said.notes ?? []).join("\n");
        // purr's own words, about what the front end wrote
        const theirs = !said.code.startsWith("PGD") && said.severity === "error";
        return { file, line: said.line, code: said.code, severity: said.severity, stage: theirs ? "purr" : "lowering", message: said.message + (notes ? `\n${notes}` : "") };
    });
    return { ok: !!answer?.ok && !faults.length, problems: [...problems, ...faults] };
}

/** `folder` as `template` is, after a run changed `changed` in it */
export function reset({ folder, template, changed }) {
    for (const path of changed) cpSync(join(template, path), join(folder, path));
    rmSync(join(folder, ".godot/purr"), { recursive: true, force: true });
    for (const name of existsSync(join(folder, "purr.generated")) ? readdirSync(folder).filter((one) => one === "purr.generated") : []) rmSync(join(folder, name), { recursive: true, force: true });
}
