// The web's TypeScript, made simulated by `purr port` (packages/vite/src/port). It leaves a class that extends Phaser's or
// three.js's object whole, as its game part has to go in a class of its own. The marks (web/take.mjs) stand in for the developer
// who does that, by the words alone, whatever the code does:
//
//   - A class with an `update`, `tick` or `fixedUpdate` method extends Simulated in place of the engine's object, with the
//     project's classes above and under it. Scenes, managers, cameras, sound, input and the page's own are left, by their names,
//     bases and folders.
//   - That method is marked @simulate where it takes nothing but times, which become Match's own. One that another class made
//     simulated calls itself stays that class's to call.
//   - `super(...)` passes nothing. A field of the engine's or the browser's types needs no mark.
//
// web_marked.mjs has those marks on every class with a tick, in place of `purr port`: more scripts of the same projects, so it
// says more of what a change to the lowering refuses.
//
// Everything else stays as its author wrote it. Then @purrnet/vite's lowering takes the project, as its plugin does, and
// `purr schedule` checks the Purr it wrote. The project's packages aren't installed and nothing of it runs: TypeScript has
// the types of Phaser and three.js that this repository's own packages are built with, and an error it says of the project
// untouched, for want of a package's types or of the version it was written for, isn't counted.

import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { run } from "../../tools/test_program.mjs";
import { fault, linesOf, problemsOf, textOf } from "./said.mjs";

const here = dirname(fileURLToPath(import.meta.url)), web = join(here, "../../web"), vite = join(web, "packages/vite");

export const needs = ["purr"];
export const kinds = ["*.ts", "*.tsx", "tsconfig.json"];

export async function tools(options) {
    if (!existsSync(join(vite, "dist/lower/index.js"))) throw new Error(`the web's packages aren't built: npm ci && npm run build in ${web}`);
    return { purr: resolve(options.purr) };
}

async function take(folder, asked, seconds = 300) {
    const out = resolve(`${folder}.out.json`), file = resolve(`${folder}.asked.json`);
    rmSync(out, { force: true });
    writeFileSync(file, JSON.stringify({ ...asked, folder, vite, out }));
    const ran = await run(process.execPath, [join(here, "web/take.mjs"), file], { what: `web/take.mjs ${asked.do}`, seconds });
    if (existsSync(out)) return { answer: JSON.parse(readFileSync(out, "utf8")), faults: [] };
    return { answer: null, faults: [fault(ran.late ? "hang" : "crash", `${asked.do}: ${ran.why ?? "it gave no answer"}\n${ran.out.slice(0, 900)}`)] };
}

const known = new Map(); // What TypeScript says of each project as it came

export const prepare = (asked) => asked.slot(() => prepared(asked));

async function prepared({ project, source, folder }) {
    cpSync(source, folder, { recursive: true, filter: (path) => !/[\\/](\.git|\.fetched|node_modules)$/.test(path) });
    const own = join(folder, "tsconfig.json"), strict = existsSync(own) && /"strict"\s*:\s*true/.test(textOf(own)), modules = join(web, "node_modules").replaceAll("\\", "/");
    writeFileSync(own, JSON.stringify({
        compilerOptions: {
            target: "ES2022", module: "ESNext", moduleResolution: "Bundler", lib: ["ES2022", "DOM", "DOM.Iterable"], strict, noEmit: true, skipLibCheck: true, esModuleInterop: true, resolveJsonModule: true,
            types: [`${modules}/phaser`], paths: { "@purrnet/cheetah": [`${modules}/@purrnet/cheetah/dist/index.d.ts`], phaser: [`${modules}/phaser/types/phaser.d.ts`], three: [`${modules}/@types/three/index.d.ts`], "three/*": [`${modules}/@types/three/*`] },
        },
        include: project.code ?? ["src"],
    }, null, 1));
    const { answer, faults } = await take(folder, { do: "look" });
    if (!answer) throw new Error(faults[0].message);
    known.set(project.id, new Set(answer.errors.map((error) => `${error.file}: ${error.message}`)));
    return { scripts: answer.scripts.map((path) => ({ path, lines: linesOf(textOf(join(folder, path))) })), broken: [] };
}

export const copy = (from, to) => cpSync(from, to, { recursive: true });

export async function port({ folder, chosen }) {
    const ran = await run(process.execPath, [join(vite, "bin/purr-port.mjs"), "--write", "--json", "--project", folder, ...chosen.map((path) => join(folder, path))], { what: "purr port", seconds: 300 });
    let tool;
    try {
        tool = JSON.parse(ran.out);
    } catch {
        return { faults: [fault(ran.late ? "hang" : "crash", `purr port: ${ran.why ?? "it gave no answer"}\n${ran.out.slice(0, 900)}`)], ported: [], plain: [], changed: [] };
    }
    const own = tool.files.map(({ path, broughtIn }) => ({ path, why: broughtIn ?? "chosen" })), has = new Set(own.map(({ path }) => path));
    const { answer, faults } = await take(folder, { do: "mark", chosen });
    const marked = (answer?.ported ?? []).filter(({ path }) => !has.has(path)).map(({ path, why }) => ({ path, why: `marked, as it extends an engine's object: ${why}` }));
    const ported = [...own, ...marked], plain = [...tool.stays, ...answer?.plain ?? []].filter(({ path }) => !ported.some((one) => one.path === path));
    return { faults, ported, plain: plain.map(({ path, why }) => ({ path, why })), changed: [...new Set([...has, ...answer?.changed ?? []])] };
}

/** The marks alone, on every class with a tick */
export async function marked({ folder, chosen }) {
    const { answer, faults } = await take(folder, { do: "mark", chosen, every: true });
    return { faults, ported: answer?.ported ?? [], plain: answer?.plain ?? [], changed: answer?.changed ?? [] };
}

export async function build({ project, folder, tools }) {
    const purr = `${folder}.out`;
    rmSync(purr, { recursive: true, force: true });
    const { answer, faults } = await take(folder, { do: "lower", purr });
    if (!answer) return { ok: false, problems: faults };
    const before = known.get(project.id), all = answer.problems.map((one) => ({ ...one, severity: "error", stage: "lowering" }));
    const problems = all.filter((one) => !(one.message.startsWith("TypeScript says: ") && before.has(`${one.file}: ${one.message.slice(17)}`)));
    if (all.length) return problems.length ? { ok: false, problems } : { ok: false, problems: [fault("harness", "only TypeScript's errors of before")] };
    mkdirSync(purr, { recursive: true });
    const said = problemsOf(await run(tools.purr, ["schedule", purr, "--dev", "--messages", "json"], { what: "purr schedule", seconds: 300 }), folder, "purr schedule");
    return { ok: !said.length, problems: said };
}

export function reset({ folder, template, changed }) {
    for (const path of changed) cpSync(join(template, path), join(folder, path));
}
