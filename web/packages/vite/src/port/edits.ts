// A script's text with what the porter writes in it: each change where it is, in the file's own way of ending a line, of quoting
// and of using semicolons, and nothing else of it moved.

import ts from "@typescript/typescript6";

const PACKAGE = "@purrnet/cheetah";

export class Edits {
    private readonly puts: { readonly from: number; readonly to: number; readonly by: string; readonly at: number }[] = [];
    private readonly uses = new Map<string, boolean>();
    /** How the file ends a line. */
    readonly newline: string;
    /** What ends a statement where the next line can't be read as more of it. */
    private readonly semicolon: boolean;
    /** What the file's own text is in. */
    private own: string | undefined;
    /** Every name that the file has or uses, but for what is asked of something: `.update`. */
    private readonly taken = new Set<string>();

    /** `quote`: the project's, for a file that has no text of its own. */
    constructor(readonly file: ts.SourceFile, readonly text: string, private readonly quote = '"') {
        this.newline = text.includes("\r\n") ? "\r\n" : "\n";
        const ends = file.statements.filter(s => ts.isImportDeclaration(s) || ts.isVariableStatement(s) || ts.isExpressionStatement(s)).slice(0, 20);
        const look = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && !(ts.isPropertyAccessExpression(n.parent) && n.parent.name === n || (ts.isClassElement(n.parent) || ts.isTypeElement(n.parent)) && n.parent.name === n)) this.taken.add(n.text);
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
        const import_ = this.import(), count = (text: string) => text.split("\n").length - 1;
        return [...this.puts, ...import_ ? [import_] : []].filter(p => p.from <= pos).reduce((n, { from, to, by }) => n + count(by) - count(this.text.slice(from, to)), count(this.text.slice(0, pos)) + 1);
    }

    private named(name: string): string {
        return this.taken.has(name) ? `Purr${name[0]!.toUpperCase()}${name.slice(1)}` : name;
    }

    /** What the file calls `name` of the package's already. */
    private imported(name: string): string | undefined {
        return this.lists().flatMap(list => [...list.elements]).find(e => (e.propertyName ?? e.name).text === name)?.name.text;
    }

    private lists(): ts.NamedImports[] {
        return this.file.statements.flatMap(s => ts.isImportDeclaration(s) && ts.isStringLiteral(s.moduleSpecifier) && s.moduleSpecifier.text === PACKAGE && s.importClause && !s.importClause.isTypeOnly
            && s.importClause.namedBindings && ts.isNamedImports(s.importClause.namedBindings) ? [s.importClause.namedBindings] : []);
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

    /** The text with every change, and what it imports for them. */
    done(): string {
        const puts = [...this.puts], import_ = this.import();
        if (import_) puts.push({ ...import_, at: -1 });
        let text = this.text;
        for (const { from, to, by } of puts.sort((a, b) => b.from - a.from || b.at - a.at)) text = text.slice(0, from) + by + text.slice(to);
        return text;
    }

    private import(): { readonly from: number; readonly to: number; readonly by: string } | null {
        if (!this.uses.size) return null;
        const names = [...this.uses].sort(([a, one], [b, other]) => Number(one) - Number(other) || (a.toLowerCase() < b.toLowerCase() ? -1 : 1))
            .map(([name, isType]) => `${isType ? "type " : ""}${name}${isType || this.named(name) === name ? "" : ` as ${this.named(name)}`}`);
        const list = this.lists()[0], last = list?.elements.at(-1);
        if (last) return { from: last.end, to: last.end, by: `, ${names.join(", ")}` };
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
