// A script's text with what the porter writes in it: each change where it is, in the file's own way of ending a line, of quoting
// and of using semicolons, and nothing else of it moved.

import { dirname, relative } from "node:path";
import ts from "@typescript/typescript6";

const PACKAGE = "@purrnet/cheetah";

interface Put {
    readonly from: number;
    readonly to: number;
    readonly by: string;
    readonly at: number;
}

/** `text`, which starts at `start` of its file, with `puts`. What is put in at a place comes before what stands for what was there. */
function changed(text: string, puts: readonly Put[], start: number): string {
    const isIn = (p: Put) => Number(p.from === p.to);
    for (const { from, to, by } of [...puts].sort((a, b) => b.from - a.from || isIn(a) - isIn(b) || b.at - a.at)) text = text.slice(0, from - start) + by + text.slice(to - start);
    return text;
}

export class Edits {
    private readonly puts: Put[] = [];
    private readonly uses = new Map<string, boolean>();
    /** How the file ends a line. */
    readonly newline: string;
    /** What ends a statement where the next line can't be read as more of it. */
    readonly semicolon: boolean;
    /** What the file's own text is in. */
    private own: string | undefined;
    /** Every name that the file has or uses, but for what is asked of something, `.update`, or in it, `{ rotation: 1 }`. */
    private readonly taken = new Set<string>();

    /** `quote`: the project's, for a file that has no text of its own. */
    constructor(readonly file: ts.SourceFile, readonly text: string, private readonly quote = '"') {
        this.newline = text.includes("\r\n") ? "\r\n" : "\n";
        const ends = file.statements.filter(s => ts.isImportDeclaration(s) || ts.isVariableStatement(s) || ts.isExpressionStatement(s)).slice(0, 20);
        const look = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && !(ts.isPropertyAccessExpression(n.parent) && n.parent.name === n || (ts.isClassElement(n.parent) || ts.isTypeElement(n.parent) || ts.isPropertyAssignment(n.parent)) && n.parent.name === n)) this.taken.add(n.text);
            if (ts.isStringLiteral(n) && !ts.isJsxAttribute(n.parent)) this.own ??= text[n.getStart(file)];
            ts.forEachChild(n, look);
        };
        look(file);
        this.semicolon = !ends.length || ends.filter(s => text[s.end - 1] === ";").length * 2 >= ends.length;
    }

    get any(): boolean {
        return this.puts.length > 0;
    }

    put(from: number, to: number, by: string): void {
        this.puts.push({ from, to, by, at: this.puts.length });
    }

    /** A name of the package's in this file: its own, or another where the file has one of that name. */
    use(name: string): string {
        const has = this.imported(name);
        if (has) return has;
        this.uses.set(name, false);
        return this.named(name);
    }

    /** One of its types, which the file imports as one. */
    type(name: string): void {
        if (!this.imported(name)) this.uses.set(name, true);
    }

    /** The line, from 1, that what is at `pos` in the text as it was is on in the one that `done` gives. */
    line(pos: number): number {
        const import_ = this.import(), count = (text: string) => text.split("\n").length - 1, all = [...this.puts, ...import_ ? [import_] : []];
        // (What something else stands for now: where that starts)
        const within = all.find(p => p.from <= pos && pos < p.to);
        pos = within?.from ?? pos;
        return all.filter(p => p !== within && p.from <= pos).reduce((n, { from, to, by }) => n + count(by) - count(this.text.slice(from, to)), count(this.text.slice(0, pos)) + 1);
    }

    private named(name: string): string {
        return this.taken.has(name) ? `Purr${name[0]!.toUpperCase()}${name.slice(1)}` : name;
    }

    /** Imports `name` from another file of the project's, `path`, under what the file imports already. */
    bring(name: string, path: string): void {
        const all = this.file.statements.filter(ts.isImportDeclaration), ends = all.map(s => (s.moduleSpecifier as ts.StringLiteral).text).filter(s => s.startsWith(".")).map(s => /\.[jt]sx?$/.exec(s)?.[0] ?? "");
        const from = relative(dirname(this.file.fileName), path).replaceAll("\\", "/").replace(/\.tsx?$/, as => ends[0]?.startsWith(".t") ? as : ends[0] ?? ""), quote = this.own ?? this.quote, at = all.at(-1);
        const line = `import { ${name} } from ${quote}${from.startsWith(".") ? "" : "./"}${from}${quote}${this.semicolon ? ";" : ""}`;
        if (at) this.put(at.end, at.end, `${this.newline}${line}`);
        else this.put(0, 0, `${line}${this.newline}`);
    }

    /** What the file calls `name` of the package's already. */
    private imported(name: string): string | undefined {
        return this.lists().flatMap(list => [...list.elements]).find(e => (e.propertyName ?? e.name).text === name)?.name.text;
    }

    private lists(): ts.NamedImports[] {
        return this.file.statements.flatMap(s => ts.isImportDeclaration(s) && ts.isStringLiteral(s.moduleSpecifier) && s.moduleSpecifier.text === PACKAGE && s.importClause && !s.importClause.isTypeOnly
            && s.importClause.namedBindings && ts.isNamedImports(s.importClause.namedBindings) ? [s.importClause.namedBindings] : []);
    }

    /** What its lines are moved in by. */
    get unit(): string {
        return /\n(\t| {2,8})[^\s*]/.exec(this.text)?.[1] ?? "    ";
    }

    /** The space that the line of `at` starts with. */
    indentOf(at: number): string {
        const start = this.text.lastIndexOf("\n", at - 1) + 1;
        return /^[ \t]*/.exec(this.text.slice(start, at))![0];
    }

    /** `lines` first in the body `block`, each on a line of its own where the body has several. */
    first(block: ts.Block, lines: readonly string[]): void {
        if (!lines.length) return;
        const open = block.getStart(this.file) + 1, next = block.statements[0], from = next?.getStart(this.file) ?? block.end - 1;
        const ended = (line: string, last: boolean) => line + (this.semicolon || last && next && "([`+-/".includes(this.text[from]!) ? ";" : "");
        const all = lines.map((line, i) => ended(line, i === lines.length - 1));
        if (!this.text.slice(open, block.end).includes("\n")) { // { this.x = 1; }
            this.put(open, open, ` ${lines.map(line => `${line};`).join(" ")}${next ? "" : " "}`);
            return;
        }
        const outer = this.indentOf(block.end - 1), inner = next && this.text.slice(open, from).includes("\n") ? this.indentOf(from) : outer + (this.text.includes("\n\t") ? "\t" : "    ");
        this.put(open, open, all.map(line => `${this.newline}${inner}${line}`).join(""));
    }

    /** What stands between `from` and `to` with what `write` puts there, which is none of this text's own changes then: for a line that goes elsewhere. */
    written(from: number, to: number, write: () => void): string {
        const had = this.puts.length;
        write();
        return changed(this.text.slice(from, to), this.puts.splice(had), from);
    }

    /** Takes the lines of `first` to `last` out, with what is said above them where that is theirs alone. */
    cut(first: ts.Node, last = first): void {
        const { text, file } = this, lineOf = (pos: number) => text.lastIndexOf("\n", pos - 1) + 1, endOf = (pos: number) => text.indexOf("\n", pos) < 0 ? text.length : text.indexOf("\n", pos) + 1;
        const isEmpty = (from: number, to: number) => !text.slice(from, to).trim();
        let from = first.getStart(file), to = last.end;
        if (!isEmpty(lineOf(from), from) || !/^[ \t]*[;,]?[ \t]*(?:\/\/[^\n]*)?\r?\n/.test(text.slice(to))) { // { this.x = 1; this.y = 2; }
            // (With the space before it where it was the last of its line)
            const after = /^[ \t]*/.exec(text.slice(to))![0].length, isEnd = /^[;,]?[ \t]*\r?\n/.test(text.slice(to));
            if (isEnd && !isEmpty(lineOf(from), from)) from -= /[ \t]*$/.exec(text.slice(lineOf(from), from))![0].length;
            this.put(from, to + after, "");
            return;
        }
        from = lineOf(from);
        to = endOf(to);
        const below = text.slice(to, endOf(to)), isLast = !below.trim() || /^\s*(?:[})\]]|\/[/*])/.test(below);
        if (isLast) for (const c of [...ts.getLeadingCommentRanges(text, first.getFullStart()) ?? []].reverse()) {
            if (!isEmpty(c.end, from) || text.slice(c.end, from).split("\n").length > 2 || !isEmpty(lineOf(c.pos), c.pos)) break;
            from = lineOf(c.pos);
        }
        // (One empty line stays of two)
        const above = text.slice(lineOf(Math.max(0, from - 1)), from);
        if (from && to < text.length && !below.trim() && (!above.trim() || /[{[(]\s*$/.test(above))) to = endOf(to);
        else if (from && !above.trim() && /^\s*[})\]]/.test(below)) from = lineOf(from - 1);
        this.put(from, to, "");
    }

    /** Takes those of a list that `goes` says out, with the commas between. */
    without(list: ts.NodeArray<ts.Node>, goes: readonly boolean[]): void {
        const stays = list.findIndex((_, i) => !goes[i]);
        if (stays < 0) {
            if (list.length) this.put(list.pos, list.end, "");
            return;
        }
        if (stays) this.put(list[0]!.getStart(this.file), list[stays]!.getStart(this.file), "");
        for (let i = stays + 1; i < list.length; i++) {
            let last = i;
            while (last < list.length && goes[last]) last++;
            if (last > i) this.put(list[i - 1]!.end, list[last - 1]!.end, "");
            i = last;
        }
    }

    /** The text with every change, and what it imports for them. */
    done(): string {
        const import_ = this.import();
        return changed(this.text, [...this.puts, ...import_ ? [{ ...import_, at: -1 }] : []], 0);
    }

    private import(): { readonly from: number; readonly to: number; readonly by: string } | null {
        if (!this.uses.size) return null;
        const key = (name: string) => `${Number(name.startsWith("type "))}${name.toLowerCase()}`, sorted = (all: readonly string[]) => [...all].sort((a, b) => key(a) < key(b) ? -1 : 1);
        const names = sorted([...this.uses].map(([name, isType]) => `${isType ? "type " : ""}${name}${isType || this.named(name) === name ? "" : ` as ${this.named(name)}`}`));
        const list = this.lists()[0], last = list?.elements.at(-1);
        if (list && last) {
            // (In a list that is in order, in its order)
            const from = list.elements[0]!.getStart(this.file), has = list.elements.map(e => e.getText(this.file)), all = has.join(", ");
            if (this.text.slice(from, last.end) === all && sorted(has).join(", ") === all) return { from, to: last.end, by: sorted([...has, ...names]).join(", ") };
            return { from: last.end, to: last.end, by: `, ${names.join(", ")}` };
        }
        const first = this.file.statements.find(ts.isImportDeclaration), quote = this.own ?? this.quote;
        const line = `import { ${names.join(", ")} } from ${quote}${PACKAGE}${quote}${this.semicolon ? ";" : ""}${this.newline}`;
        // (Above the first import, under what the file says of itself)
        if (first) return { from: first.getStart(this.file), to: first.getStart(this.file), by: line };
        const at = this.head();
        return { from: at, to: at, by: line + this.newline };
    }

    /** Where the file's own head ends: a licence or the like, which an empty line parts from what comes after. */
    private head(): number {
        const start = ts.getShebang(this.text)?.length ?? 0;
        let at = start;
        for (const { end } of ts.getLeadingCommentRanges(this.text, start) ?? []) {
            const after = /^[ \t]*\r?\n(?:[ \t]*\r?\n)+/.exec(this.text.slice(end));
            if (after) at = end + after[0].length;
        }
        return at || (start ? this.text.indexOf("\n", start) + 1 : 0);
    }
}
