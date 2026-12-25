// The game's schedule as purr prints it for a tool (`purr schedule --json`), in the
// TypeScript's own names: the dev server's page of it, whose names open the editor at their lines, and the hints of the
// lines that keep a method on one thread.

import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { shown } from "./output.js";

/** The page of the dev server that shows it. */
export const SCHEDULE = "/@purrnet/vite/schedule";

interface Place {
    readonly file?: string;
    readonly line?: number;
    readonly column?: number;
}

export interface Schedule {
    readonly lines: readonly { readonly spans: readonly (Place & { readonly text: string; readonly tip?: string })[] }[];
    readonly systems: readonly (Place & { readonly name: string })[];
    readonly hints: readonly (Place & { readonly id: string; readonly asked: boolean; readonly message: string })[];
}

/** The start of a page of the dev server's own: this one, and the profiler's (profiler.ts). */
export const head = (title: string, style = "") => `<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width">
<title>${title}</title>
<style>
:root { color-scheme: light dark; }
body { margin: 1.5rem; font: 13px/1.6 ui-monospace, Consolas, Menlo, monospace; }
pre { margin: 0; font: inherit; }
a { color: LinkText; text-decoration: none; }
a:hover, a:focus-visible { text-decoration: underline; }${style}
</style>
`;

// A name opens in the editor by Vite's own route. The page is read again when the person comes back to it, so it's of
// the code as it is after an edit.
const SCRIPT = `<script type="module">
let left = false;
addEventListener("blur", () => { left = true; });
addEventListener("focus", () => { if (left) location.reload(); });
addEventListener("click", event => {
    const link = event.target.closest("a[data-at]");
    if (!link) return;
    event.preventDefault();
    fetch("../../__open-in-editor?file=" + encodeURIComponent(link.dataset.at));
});
</script>
`;

const escaped = (text: string) => text.replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]!);

/** The page, of what `purr schedule --json` printed. */
export function schedulePage(json: string, root: string): string {
    const { lines } = JSON.parse(json) as Schedule;
    const text = lines.map(line => line.spans.map(span => {
        const words = escaped(span.text);
        if (!span.file) return span.tip ? `<span title="${escaped(span.tip)}">${words}</span>` : words;
        const at = `${span.file}:${span.line}:${span.column}`;
        return `<a href="#" data-at="${escaped(at)}" title="${escaped(span.tip ?? `${shown(span.file, root)}:${span.line}`)}">${words}</a>`;
    }).join("")).join("\n");
    return `${head("Schedule")}<pre>${text}</pre>\n${SCRIPT}`;
}

/** The page of a game that doesn't build: why, as the overlay has it. */
export function scheduleRefused(why: string): string {
    return `${head("Schedule")}<pre>${escaped(why)}</pre>\n${SCRIPT}`;
}

/**
 * The hints of the build in `out`, each as a warning is said, by what it says without its line: one that only moved
 * was said already. None of a build that isn't the dev server's, which has no schedule beside it.
 */
export function threadHints(out: string, root: string): Map<string, string> {
    const file = join(out, "schedule.json");
    const said = new Map<string, string>();
    if (!existsSync(file)) return said;
    const { hints } = JSON.parse(readFileSync(file, "utf8")) as Schedule;
    for (const hint of hints) {
        if (!hint.asked || !hint.file) continue;
        const words = `warning ${hint.id}: ${hint.message}`;
        said.set(`${hint.file}\n${words}`, `${shown(hint.file, root)}:${hint.line}:${hint.column}: ${words}`);
    }
    return said;
}
