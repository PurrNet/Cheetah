// A port said, in the words and the JSON of `purr port` for Unity's scripts (compiler/csharp/Porter/Porter.Say.cs): each script's
// changes as a diff, what was done and why, what stays as it is, and what is left.

import { createHash } from "node:crypto";
import type { Port, PortFile, PortLeft } from "./index.js";

const WORDS = { split: "split", simulated: "simulated", tick: "tick", view: "wrapped", fix: "fixed" } as const;

const isSimulated = (port: Port) => !port.files.length && !port.left.length;

/** 0 nothing to do, 3 all of it ported, 4 something left. */
export function codeOf(port: Port): number {
    return port.left.length || port.typescript.length && port.files.length ? 4 : port.files.length ? 3 : 0;
}

/** What `purr port` prints. */
export function say(port: Port): string {
    const all: string[] = [], list = (title: string, rows: readonly string[]) => {
        if (rows.length) all.push("", title, ...rows.map(row => `  ${row}`));
    };
    for (const file of port.files) all.push(`${file.path}: ported${file.broughtIn ? ` (not chosen: ${file.broughtIn})` : ""}`, ...diff(file.before, file.after, file.path));
    list("Done:", port.files.flatMap(f => f.changes.map(c => `${f.path}:${c.line}: ${WORDS[c.step]}: ${c.what}${c.why ? `: ${c.why}` : ""}`)));
    list("Stays as it is:", port.stays.map(s => `${s.path}:${s.line}: ${s.why}`));
    list("Check these:", port.check.map(row));
    list("TypeScript's own errors, from before:", port.typescript.map(row));
    list(`Left for you (${port.left.length} ${port.left.length === 1 ? "thing" : "things"}):`, port.left.map(row));
    if (isSimulated(port)) all.push(...all.length ? [""] : [], port.stays.length ? "Nothing to port." : "Nothing to do. These scripts are already simulated.");
    return `${all.join("\n")}\n`;
}

const row = (of: PortLeft) => `${of.path}:${of.lines.join(",")}: ${of.code ? `${of.code}: ` : ""}${of.message}`;

/** The same as data. `more`: what the command adds to it. */
export function json(port: Port, more: Readonly<Record<string, unknown>>): string {
    const left = (all: readonly PortLeft[]) => all.map(({ path, lines, code, message }) => ({ path, lines, id: code, message }));
    return `${JSON.stringify({
        project: port.root,
        files: port.files.map(f => ({ path: f.path, before: digest(f), changed: true, ...f.broughtIn ? { broughtIn: f.broughtIn } : {}, after: Buffer.from(f.after).toString("base64"),
            diff: `${diff(f.before, f.after, f.path).join("\n")}\n`, changes: f.changes.map(c => ({ ...c, changesWhoRuns: false })) })),
        stays: port.stays, check: left(port.check), left: left(port.left), typescriptErrors: left(port.typescript), ...more,
    }, null, 2)}\n`;
}

const digest = (file: PortFile) => createHash("sha256").update(file.before).digest("hex");

/** A unified diff of two texts by their lines, three around each change. */
export function diff(before: string, after: string, path: string): string[] {
    const script = scriptOf(lines(before), lines(after)), all = [`--- ${path}`, `+++ ${path} (ported)`], AROUND = 3;
    for (let i = 0; i < script.length;) {
        if (script[i]!.kind === " ") {
            i++;
            continue;
        }
        let end = i;
        for (let j = i; j < script.length && j - end <= AROUND * 2; j++) if (script[j]!.kind !== " ") end = j;
        const part = script.slice(Math.max(0, i - AROUND), end + AROUND + 1), has = (kind: string) => part.filter(s => s.kind !== kind).length;
        all.push(`@@ -${part[0]!.a + 1},${has("+")} +${part[0]!.b + 1},${has("-")} @@`, ...part.map(s => s.kind + s.text));
        i = end + 1;
    }
    return all;
}

function lines(text: string): string[] {
    const all = text.replace(/\r\n/g, "\n").split("\n");
    return all.at(-1) === "" ? all.slice(0, -1) : all;
}

interface Row {
    readonly kind: " " | "-" | "+";
    readonly text: string;
    readonly a: number;
    readonly b: number;
}

/** Each line kept, taken out or put in: the longest run of lines the two share. What they start and end with alike is no part of the search. */
function scriptOf(a: readonly string[], b: readonly string[]): Row[] {
    let top = 0, end = 0;
    while (top < a.length && top < b.length && a[top] === b[top]) top++;
    while (end < a.length - top && end < b.length - top && a[a.length - 1 - end] === b[b.length - 1 - end]) end++;
    const rows = a.length - top - end, cols = b.length - top - end, same = new Uint32Array((rows + 1) * (cols + 1)), at = (i: number, j: number) => i * (cols + 1) + j;
    for (let i = rows - 1; i >= 0; i--) for (let j = cols - 1; j >= 0; j--) same[at(i, j)] = a[top + i] === b[top + j] ? same[at(i + 1, j + 1)]! + 1 : Math.max(same[at(i + 1, j)]!, same[at(i, j + 1)]!);
    const all: Row[] = a.slice(0, top).map((text, i) => ({ kind: " ", text, a: i, b: i }));
    for (let i = 0, j = 0; i < rows || j < cols;) {
        const place = { a: top + i, b: top + j };
        if (i < rows && j < cols && a[top + i] === b[top + j]) all.push({ kind: " ", text: a[top + i++]!, ...place }), j++;
        else if (i < rows && (j === cols || same[at(i + 1, j)]! >= same[at(i, j + 1)]!)) all.push({ kind: "-", text: a[top + i++]!, ...place });
        else all.push({ kind: "+", text: b[top + j++]!, ...place });
    }
    for (let k = end; k > 0; k--) all.push({ kind: " ", text: a[a.length - k]!, a: a.length - k, b: b.length - k });
    return all;
}
