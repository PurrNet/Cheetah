// What purr says with `--messages json`, as the harness's problems, and a project's files.

import { existsSync, readFileSync, readdirSync } from "node:fs";
import { isAbsolute, join, relative } from "node:path";

/**
 * Every error of `ran` (test_program.mjs's run of purr) in the project `folder`. One whose place is in Purr, and not in a
 * file of the developer's, is about what the front end wrote: stage `purr`, which is a bug of its own.
 */
export function problemsOf(ran, folder, what) {
    const problems = [];
    let ended = false;
    for (const line of ran.out.split(/\r?\n/)) {
        if (!line.startsWith("{")) continue;
        let one;
        try {
            one = JSON.parse(line);
        } catch {
            continue;
        }
        if (one.event === "end") ended = true;
        if (one.event !== "message" || one.severity !== "error") continue;
        const inside = one.file && isAbsolute(one.file) ? relative(folder, one.file).replaceAll("\\", "/") : (one.file ?? ""), written = !inside || /\.purr$/.test(inside);
        problems.push({ file: written ? "" : inside, line: written ? 0 : one.line ?? 0, code: one.code ?? "", severity: "error", stage: written ? "purr" : "lowering",
            message: [one.text, ...(one.notes ?? [])].join("\n") + (written && one.source ? `\n${one.source.trim()}` : "") });
    }
    if (ran.late) problems.push(fault("hang", `${what}: ${ran.why}`));
    else if (!problems.length && ran.why && !(ended && ran.code === 0)) problems.push(fault("crash", `${what}: ${ran.why}\n${ran.out.slice(-600)}`));
    return problems;
}

export const fault = (stage, message) => ({ file: "", line: 0, code: "", severity: "error", stage, message });

/** The files under `folder` that `kinds` matches, by their paths in it, in order. */
export function filesOf(folder, kinds) {
    if (!existsSync(folder)) return [];
    return readdirSync(folder, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile() && kinds.test(entry.name))
        .map((entry) => relative(folder, join(entry.parentPath, entry.name)).replaceAll("\\", "/")).sort();
}

export const textOf = (file) => readFileSync(file, "utf8").replace(/^\uFEFF/, "").replaceAll("\r\n", "\n");
export const linesOf = (text) => text.split("\n").filter((line) => line.trim()).length;
