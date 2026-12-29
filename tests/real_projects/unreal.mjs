// Unreal's C++. The plugin has no Make Simulated, so `mark` stands in for it: it writes what the plugin's pages tell a
// developer to write, by the words alone, whatever the code does.
//
//   - A class whose base is AActor, APawn or ACharacter derives from ASimulatedActor, and one of UActorComponent from
//     USimulatedComponent, with Simulated.h included. The project's classes above and under it come along.
//   - Tick and TickComponent become a SIMULATE method, with Match::DeltaTime() as their seconds, BeginPlay an ON(Spawned) one and
//     EndPlay an ON(Destroyed) one, and a Super:: call of Unreal's own goes.
//   - A member with no UPROPERTY gets one, where it is of a type UPROPERTY takes: that is what makes it the match's.
//
// Everything else stays as its author wrote it. `purr unreal` then lowers the project's Source, as the plugin does, and
// `purr schedule` checks the Purr it wrote. No Unreal is started, so what the C++ compiler or the header tool would say
// of the marked code isn't known, and neither is what a Blueprint or a level brings.

import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { run } from "../../tools/test_program.mjs";
import { fault, filesOf, linesOf, problemsOf, textOf } from "./said.mjs";

const library = join(dirname(fileURLToPath(import.meta.url)), "../../unreal/Purr/Source/Purr/Simulated");

export const needs = ["purr"];
export const kinds = ["*.h", "*.cpp", "*.inl", "*.uproject"];

export const tools = async (options) => ({ purr: resolve(options.purr) });

const BASES = { AActor: "ASimulatedActor", APawn: "ASimulatedActor", ACharacter: "ASimulatedActor", UActorComponent: "USimulatedComponent" };
const CLASS = /\bclass\s+(?:[A-Z0-9_]+_API\s+)?(\w+)(?:\s+final)?\s*:\s*public\s+(\w+)/g;

/** Every class of the project's headers that is an Actor or a component by its bases: name → { file, base, root } */
function classesOf(folder) {
    const all = new Map();
    for (const file of filesOf(folder, /\.h$/)) for (const [, name, base] of textOf(join(folder, file)).matchAll(CLASS)) all.set(name, { name, file, base });
    for (const one of all.values()) {
        let top = one;
        for (let up = 0; all.has(top.base) && up < 50; up++) top = all.get(top.base);
        one.root = top.base;
    }
    return new Map([...all].filter(([, one]) => BASES[one.root]));
}

export async function prepare({ source, folder }) {
    cpSync(source, folder, { recursive: true, filter: (path) => !/[\\/]\.(git|fetched)$/.test(path) });
    const files = [...new Set([...classesOf(folder).values()].map((one) => one.file))].sort();
    return { scripts: files.map((path) => ({ path, lines: linesOf(textOf(join(folder, path))) })), broken: [] };
}

export const copy = (from, to) => cpSync(from, to, { recursive: true });

// The text between the { at `open` and its }, by the braces outside of strings and comments
function endOf(text, open) {
    for (let at = open, deep = 0; at < text.length; at++) {
        const two = text.slice(at, at + 2);
        if (two === "//") at = (text.indexOf("\n", at) + 1 || text.length) - 1;
        else if (two === "/*") at = (text.indexOf("*/", at + 2) + 2 || text.length + 1) - 1;
        else if (text[at] === '"' || text[at] === "'") {
            for (const quote = text[at++]; at < text.length && text[at] !== quote && text[at] !== "\n"; at++) if (text[at] === "\\") at++;
        } else if (text[at] === "{") deep++;
        else if (text[at] === "}" && --deep === 0) return at;
    }
    return text.length;
}

const EVENTS = [
    { name: "Tick", as: "MatchTick", mark: "SIMULATE()", takes: /float\s+(\w+)/ },
    { name: "TickComponent", as: "MatchTick", mark: "SIMULATE()", takes: /float\s+(\w+)/ },
    { name: "BeginPlay", as: "MatchBegin", mark: "ON(Spawned)" },
    { name: "EndPlay", as: "MatchEnd", mark: "ON(Destroyed)" },
];
const HELD = /^(?!.*(?:std::|Delegate|Signature|Handle\b|T(?:Unique|Shared|Weak)Ptr|TSharedRef|TFunction))(?:const\s+)?(?:class\s+|struct\s+|enum\s+)?(?:bool|float|double|u?int(?:8|16|32|64)?|[FAUE][A-Z]\w*(?:::\w+)?|T(?:Array|Map|Set|SubclassOf|EnumAsByte|ObjectPtr)\s*<.*>)\s*\*?\s*(?:const\s*)?\w+(?:\s*=\s*[^;]+|\s*\{[^;]*\})?;/;

/** The classes `chosen` (headers, or "." for all) marked, with their families. */
export function mark(folder, chosen) {
    const all = classesOf(folder), taken = new Map();
    const take = (one, why) => {
        if (taken.has(one.name)) return;
        taken.set(one.name, why);
        if (all.has(one.base)) take(all.get(one.base), `${one.name} derives from it`);
        for (const under of all.values()) if (under.base === one.name) take(under, `it derives from ${one.name}`);
    };
    for (const one of all.values()) if (chosen.includes(".") || chosen.includes(one.file)) take(one, "chosen");
    const changed = new Set(), texts = new Map(), text = (file) => texts.get(file) ?? texts.set(file, textOf(join(folder, file))).get(file);
    const put = (file, was) => {
        if (was === text(file)) return;
        texts.set(file, was);
        changed.add(file);
    };
    // Whether a class above `one`, in the project, has the event
    const above = (one, event) => {
        for (let up = all.get(one.base); up; up = all.get(up.base)) if (new RegExp(`\\b${event}\\s*\\(`).test(bodyOf(text(up.file), up.name))) return true;
        return false;
    };
    const bodyOf = (of, name) => {
        const at = new RegExp(`\\bclass\\s+(?:[A-Z0-9_]+_API\\s+)?${name}(?:\\s+final)?\\s*:`).exec(of), open = at ? of.indexOf("{", at.index) : -1;
        return open < 0 ? "" : of.slice(open, endOf(of, open) + 1);
    };
    const sources = filesOf(folder, /\.(cpp|inl)$/);
    // Asked before any is renamed
    const begins = new Map([...taken.keys()].map((name) => [name, Object.fromEntries(EVENTS.map((event) => [event.name, above(all.get(name), event.name)]))]));
    for (const name of taken.keys()) {
        const one = all.get(name), was = text(one.file);
        let body = bodyOf(was, name);
        if (!body) continue;
        const from = was.indexOf(body);
        const calls = (code) => {
            for (const event of EVENTS) code = code.replace(new RegExp(`\\bSuper::${event.name}\\s*\\([^;]*\\)\\s*;`, "g"), begins.get(name)[event.name] ? `Super::${event.as}();` : "");
            return code;
        };
        const events = (code, scope, header) => {
            for (const event of EVENTS) {
                const ends = header ? "(?:\\s*override)?\\s*(;|\\{)" : "\\s*(\\{)";
                code = code.replace(new RegExp(`(?:virtual\\s+)?\\bvoid\\s+${scope}${event.name}\\s*\\(([^)]*)\\)${ends}`, "g"), (all, takes, end) => {
                    const seconds = event.takes?.exec(takes)?.[1], over = begins.get(name)[event.name];
                    const signature = header ? `${over ? "" : `${event.mark} `}virtual void ${event.as}()${over ? " override" : ""}` : `void ${scope}${event.as}()`;
                    return `${signature}${end === "{" ? ` {${seconds ? ` const float ${seconds} = Match::DeltaTime();` : ""}` : ";"}`;
                });
            }
            return code;
        };
        body = calls(events(body, "", true));
        // Its members, which are its body's own lines and no method's
        let deep = 0, marked = false;
        body = body.split("\n").map((line) => {
            const code = line.replace(/\/\/.*$/, "").trim(), level = deep;
            deep += (code.match(/[{(]/g) ?? []).length - (code.match(/[})]/g) ?? []).length;
            const own = level === 1 && HELD.test(code) && !marked && !/^(?:return|using|typedef|friend|static)\b/.test(code);
            if (code) marked = /^UPROPERTY\s*\(.*\)$/.test(code) || (/^UPROPERTY\b/.test(code) && !code.endsWith(";")) || (marked && level > 1);
            return own ? line.replace(/^(\s*)/, "$1UPROPERTY() ") : line;
        }).join("\n");
        const base = BASES[one.base] ?? one.base;
        const head = was.slice(0, from).replace(new RegExp(`(\\bclass\\s+(?:[A-Z0-9_]+_API\\s+)?${name}(?:\\s+final)?\\s*:\\s*public\\s+)${one.base}\\b`), `$1${base}`);
        let whole = head + body + was.slice(from + body.length - (body.length - bodyOf(was, name).length));
        if (!whole.includes('"Simulated.h"')) whole = whole.replace(/^([ \t]*#include\s+"\w+\.generated\.h")/m, '#include "Simulated.h"\n$1');
        put(one.file, whole);
        for (const file of sources) {
            const code = text(file);
            if (!code.includes(`${name}::`)) continue;
            // Each of its methods' own Super:: calls, and no other class's
            let made = events(code, `${name}::`, false);
            for (let at = 0, method = new RegExp(`\\b${name}::~?\\w+\\s*\\(`, "g"), found; (method.lastIndex = at, found = method.exec(made));) {
                const open = made.indexOf("{", found.index), stop = made.indexOf(";", found.index);
                if (open < 0 || (stop >= 0 && stop < open)) {
                    at = found.index + found[0].length;
                    continue;
                }
                const end = endOf(made, open), inside = calls(made.slice(open, end));
                made = made.slice(0, open) + inside + made.slice(end);
                at = open + inside.length;
            }
            put(file, made);
        }
    }
    for (const file of changed) writeFileSync(join(folder, file), texts.get(file));
    const ported = new Map();
    for (const [name, why] of taken) if (!ported.has(all.get(name).file) || why === "chosen") ported.set(all.get(name).file, why);
    return { ported: [...ported].map(([path, why]) => ({ path, why })), changed: [...changed] };
}

export async function port({ folder, chosen }) {
    return { faults: [], plain: [], ...mark(folder, chosen) };
}

export async function build({ project, folder, tools }) {
    const out = `${folder}.out`;
    rmSync(out, { recursive: true, force: true });
    mkdirSync(out, { recursive: true });
    const code = (project.code ?? ["."]).map((path) => join(folder, path));
    const lowered = await run(tools.purr, ["unreal", ...code, "-o", out, "--title", "Game", "--library", library, "--messages", "json"], { what: "purr unreal", seconds: 300 });
    const problems = problemsOf(lowered, folder, "purr unreal");
    if (problems.length) return { ok: false, problems };
    if (!existsSync(join(out, "game.purr"))) return { ok: false, problems: [fault("front end", "purr unreal said nothing and wrote no game.purr")] };
    // The editor's part: each class's prefab, with what its fields declare, and how far each Input Action's value goes
    const lines = readFileSync(join(out, "game.fields"), "utf8").split("\n").map((line) => line.split("\t")), of = (kind) => lines.filter((words) => words[0] === kind);
    const lives = of("life").map((words) => words[1]);
    writeFileSync(join(out, "classes.purr"), of("class").map(([, name, parts]) => {
        const has = parts.trim().split(" ");
        return `prefab Class_${name} { ${has.join("; ")};${has.some((part) => lives.includes(part)) ? " UnrealLifeSpan;" : ""} Transform; }\n`;
    }).join(""));
    const actions = lines.filter((words) => words[0] === "action" || (words[0] === "asset" && words.length === 3)).map((words) => words.at(-1));
    if (actions.length) writeFileSync(join(out, "actions.purr"), `namespace UnrealActionLimits\n{\n${actions.map((field) => `    const float ${field} = 1.0;\n`).join("")}}\n`);
    const checked = await run(tools.purr, ["schedule", out, "--dev", "--messages", "json"], { what: "purr schedule", seconds: 300 });
    const said = problemsOf(checked, folder, "purr schedule");
    return { ok: !said.length, problems: said };
}

export function reset({ folder, template, changed }) {
    for (const path of changed) cpSync(join(template, path), join(folder, path));
}
