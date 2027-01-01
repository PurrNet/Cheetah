// `purr port` for TypeScript: ordinary scripts made simulated, as texts. Nothing is written here (cli.ts writes): a port is
// each script as it would be, what was done and why, and what is left.
//
// Which classes become the match's is classes.ts's, and their tick ticks.ts's. What they still need is the front end's own answer:
// the scripts are lowered as they would be, a problem with one certain fix is fixed, and they are lowered again until nothing
// changes. What has no certain fix is left, in the front end's words. A script that can't be read whole is never touched.

import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import ts from "@typescript/typescript6";
import { Frontend, type Problem } from "../lower/index.js";
import { oneEach } from "../lower/symbols.js";
import { callsOf } from "./calls.js";
import { a, choose, linesOf, type Line } from "./classes.js";
import { Edits } from "./edits.js";
import { Paces } from "./pace.js";
import { simulate, type Note } from "./ticks.js";
import { Units } from "./units.js";

export interface PortChange {
    /** In the script as it would be. */
    readonly line: number;
    readonly step: "simulated" | "tick" | "fix";
    readonly what: string;
    readonly why: string;
}

export interface PortFile {
    /** From the project's folder on. */
    readonly path: string;
    readonly before: string;
    readonly after: string;
    /** It wasn't chosen, and this is why it's here. */
    readonly broughtIn?: string;
    readonly changes: readonly PortChange[];
}

export interface PortLeft {
    readonly path: string;
    /** In the script as it would be. */
    readonly lines: readonly number[];
    /** The front end's, or "" for what the porter says itself. */
    readonly code: string;
    readonly message: string;
}

export interface Port {
    readonly root: string;
    readonly files: readonly PortFile[];
    /** The classes that stay as they are. */
    readonly stays: readonly { readonly path: string; readonly line: number; readonly name: string; readonly why: string }[];
    /** What does as it's told and is worth a look. */
    readonly check: readonly PortLeft[];
    readonly left: readonly PortLeft[];
    /** TypeScript's own errors of before the port. */
    readonly typescript: readonly PortLeft[];
}

/** What the port can't do at all. */
export class PortError extends Error {}

const ROUNDS = 40; // More than any script needs: each fixes something, or the port is done
const TRIES = 8; // Declarations tried one by one where they don't compile together

interface Fixed {
    readonly file: string;
    readonly at: number;
    readonly what: string;
}

/** A port of the scripts of the project in `root`. `chosen`: each by its whole path, and whether it was named or found in a folder. */
export function port(root: string, chosen: ReadonlyMap<string, "named" | "found">): Port {
    root = resolve(root).replace(/\\/g, "/");
    const frontend = new Frontend(root), read = frontend.read();
    if ("code" in read) throw new PortError(read.message);
    const { program } = read, checker = oneEach(program.getTypeChecker()), sources = program.getSourceFiles().filter(f => !f.isDeclarationFile && !/[\\/]node_modules[\\/]/.test(f.fileName));
    const at = (file: string) => file.startsWith(`${root}/`) ? file.slice(root.length + 1) : file, byName = new Map(sources.map(f => [f.fileName, f]));
    const left: PortLeft[] = [], stays: Port["stays"][number][] = [], picked = new Map<string, "named" | "found">();
    for (const [path, how] of chosen) {
        const file = byName.get(path) ?? byName.get(path.replace(/\\/g, "/"));
        if (file) picked.set(file.fileName, how);
        else if (how === "named") left.push({ path: at(path), lines: [1], code: "", message: "TypeScript doesn't read this file for the project. Add it to include in tsconfig.json." });
    }
    /** Files that can't be read whole, with TypeScript's word on the first place. */
    const broken = new Map(sources.flatMap(f => {
        const wrong = program.getSyntacticDiagnostics(f)[0];
        return wrong ? [[f, wrong] as const] : [];
    }));
    const unread = new Set<ts.SourceFile>(), sayBroken = (file: ts.SourceFile) => {
        if (unread.has(file)) return;
        unread.add(file);
        const wrong = broken.get(file)!;
        left.push({ path: at(file.fileName), lines: [lineAt(file, wrong.start)], code: "", message: `TypeScript can't read this file: ${ts.flattenDiagnosticMessageText(wrong.messageText, " ")} Fix it, then port again.` });
    };
    for (const name of picked.keys()) if (broken.has(byName.get(name)!)) sayBroken(byName.get(name)!);
    /** What a script has on the disk. Null for one that isn't in UTF-8, which would be written as another. */
    const onDisk = new Map<ts.SourceFile, string | null>(), textOf = (file: ts.SourceFile): string | null => {
        if (onDisk.has(file)) return onDisk.get(file) ?? null;
        const bytes = readFileSync(file.fileName), text = bytes.toString("utf8"), is = Buffer.from(text).equals(bytes) ? text : null;
        if (is === null) left.push({ path: at(file.fileName), lines: [1], code: "", message: "This file isn't written in UTF-8. Save it as UTF-8, then port again." });
        onDisk.set(file, is);
        return is;
    };
    const lines = linesOf(checker, sources), calls = callsOf(checker, sources), { ported, already, stays: kept } = choose(checker, lines, calls, picked, at);
    for (const { made, why, todo } of kept) (todo ? left : stays).push(todo ? { path: at(made.file.fileName), lines: [lineAt(made.file, made.node.name!.getStart(made.file))], code: "", message: why } as never
        : { path: at(made.file.fileName), line: lineAt(made.file, made.node.name!.getStart(made.file)), name: made.name, why } as never);

    const imports = sources.flatMap(f => f.statements.filter(ts.isImportDeclaration).slice(0, 1)), singles = imports.filter(i => i.moduleSpecifier.getText().startsWith("'")).length;
    const edits = new Map<ts.SourceFile, Edits>(), editsOf = (file: ts.SourceFile) => edits.get(file) ?? edits.set(file, new Edits(file, file.text, singles * 2 > imports.length ? "'" : '"')).get(file)!;
    const units = new Units(checker, calls), made = ported.filter(line => {
        const bad = line.all.find(one => broken.has(one.file));
        if (bad) sayBroken(bad.file);
        return !bad && line.all.every(one => textOf(one.file) !== null);
    }), done = made.map(line => ({ line, ...simulate(line, units, calls, editsOf, checker) }));
    const before = new Map<string, string>(), why = new Map<string, string>();
    for (const [file, own] of edits) {
        if (!own.any) continue;
        before.set(file.fileName, file.text);
        frontend.instead.set(file.fileName, own.done());
    }
    for (const line of made) for (const { file } of line.all) {
        if (!picked.has(file.fileName)) why.set(file.fileName, `it's in one line of classes with ${line.all.find(one => picked.has(one.file.fileName))!.name}`);
    }

    // What the front end says of them, and its own fixes
    const known = new Set(sources.filter(f => before.has(f.fileName)).flatMap(f => program.getSemanticDiagnostics(f)).filter(d => d.category === ts.DiagnosticCategory.Error)
        .map(d => `${d.file!.fileName}|${ts.flattenDiagnosticMessageText(d.messageText, "\n")}`));
    const fixes: Fixed[] = [];
    const say = () => frontend.lower({ title: "Game" }).problems;
    let problems = made.length || already.length ? say() : [];
    for (let round = 0; round < ROUNDS; round++) {
        const next = fix(problems, before, frontend.instead, fixes) ? say() : declare(frontend, problems, before, fixes);
        if (!next) break;
        problems = next;
    }
    for (const [name, text] of frontend.instead) {
        const wrong = (ts.createSourceFile(name, text, ts.ScriptTarget.Latest, false) as unknown as { parseDiagnostics: readonly unknown[] }).parseDiagnostics;
        if (wrong.length) throw new PortError(`the porter broke ${at(name)}, so nothing is written. Please report it, with that script.`);
    }

    const lineNow = (file: ts.SourceFile, pos: number) => edits.get(file)?.line(pos) ?? lineAt(file, pos);
    const files: PortFile[] = [...before].filter(([name, text]) => frontend.instead.get(name) !== text).map(([name]) => ({
        path: at(name), ...disk(textOf(byName.get(name)!)!, frontend.instead.get(name)!), ...why.has(name) ? { broughtIn: why.get(name)! } : {},
        changes: [...done.flatMap(one => one.changes).filter(c => c.file.fileName === name).map(c => ({ line: lineNow(c.file, c.at), step: c.step, what: c.what, why: c.why })),
            ...fixes.filter(f => f.file === name).map(f => ({ line: f.at, step: "fix" as const, what: f.what, why: "" }))].sort((x, y) => x.line - y.line),
    }));
    const notes = (all: readonly Note[]) => gathered(all.map(n => ({ path: at(n.file.fileName), lines: [lineNow(n.file, n.at)], code: "", message: n.message })));
    const asked = done.flatMap(one => one.left);
    left.push(...notes(asked), ...notes(pages([...made, ...already], calls, new Paces(checker, calls, units))));
    const typescript: PortLeft[] = [], ofOurs = new Set([...made, ...already].flatMap(line => line.all.map(one => one.file.fileName)));
    for (const p of problems) {
        const said = { path: at(p.file), lines: [p.line], code: p.code, message: p.message };
        if (!ofOurs.has(p.file) && !before.has(p.file) && made.length === 0) continue;
        if (p.code === "PTS0004" && asked.some(n => n.file.fileName === p.file && lineNow(n.file, n.at) === p.line && p.message.startsWith(`@simulate can't take ${n.name}:`))) continue; // (Said in the porter's words)
        (p.code === "PTS0010" && known.has(`${p.file}|${p.message.replace(/^TypeScript says: /, "")}`) ? typescript : left).push(said);
    }
    const steps = gathered(done.flatMap(one => one.steps).map(n => ({ path: at(n.file.fileName), lines: [lineNow(n.file, n.at)], code: "", message: "These lines run once a tick now. Check their speed." })));
    return { root, files, stays, check: steps, left: gathered(left), typescript: gathered(typescript) };
}

/** What is written, with the mark that some editors start a file with where it had one: TypeScript reads it without. */
function disk(before: string, after: string): { readonly before: string; readonly after: string } {
    return { before, after: before.startsWith("\uFEFF") ? `\uFEFF${after}` : after };
}

/** What the page does that the match does now: its calls of a tick, and the objects it makes. */
function pages(lines: readonly Line[], calls: ReturnType<typeof callsOf>, paces: Paces): readonly Note[] {
    const ours = new Set<ts.Node>(lines.flatMap(line => line.all.map(one => one.node))), isPage = (n: ts.Node) => !ts.findAncestor(n, p => ours.has(p)), all: Note[] = [];
    for (const line of lines) {
        // (Once for a call of several, `thing.update(dt)`: by the first that has the tick)
        const said = new Set<ts.Node>(), first = [...line.ticks].sort((x, y) => depth(line, x) - depth(line, y));
        for (const m of first) for (const call of calls.of(m)) {
            if (!isPage(call) || said.has(call)) continue;
            said.add(call);
            const name = m.name.getText(), pace = line.ticks.some(t => t.name.getText() === name && isTimed(t)) ? null : paces.of(call), other = pace && `, not ${pace.ms === null ? "only now and then" : `every ${Math.round(pace.ms)} ms`}`;
            all.push({ file: call.getSourceFile(), at: (call.expression as ts.PropertyAccessExpression).name?.getStart() ?? call.getStart(),
                message: `The match calls ${(m.parent as ts.ClassDeclaration).name!.text}.${name} each tick${other ?? ""}. Take this call out${other ? `, and count the time in ${name}` : ""}.` });
        }
        for (const { node, name } of line.all) for (const made of calls.made(node)) {
            if (isPage(made)) all.push({ file: made.getSourceFile(), at: made.getStart(), message: `The page can't make ${a(name)}. Make it in a @simulate, @on or @command method.` });
        }
    }
    return [...new Map(all.map(n => [`${n.file.fileName}|${n.at}|${n.message}`, n])).values()];
}

/** Whether `tick` reads how long it has been, by a parameter or from the match. */
function isTimed(tick: ts.MethodDeclaration): boolean {
    const names = new Set(["deltaTime", ...tick.parameters.map(p => p.name.getText())]), look = (n: ts.Node): boolean => ts.isIdentifier(n) && names.has(n.text) || !!ts.forEachChild(n, look);
    return !!tick.body && look(tick.body);
}

/** How many of the project's classes the one of `tick` extends. */
function depth(line: Line, tick: ts.MethodDeclaration): number {
    let n = 0;
    for (let at = line.all.find(one => one.node === tick.parent)?.above; at && n < line.all.length; at = at.above) n++;
    return n;
}

/** The same said of several lines of a file, once. */
function gathered(all: readonly PortLeft[]): PortLeft[] {
    const by = new Map<string, { path: string; lines: number[]; code: string; message: string }>();
    for (const one of all) {
        const key = `${one.path}|${one.code}|${one.message}`, has = by.get(key);
        if (!has) by.set(key, { ...one, lines: [...one.lines] });
        else for (const line of one.lines) if (!has.lines.includes(line)) has.lines.push(line);
    }
    return [...by.values()].map(one => ({ ...one, lines: one.lines.sort((x, y) => x - y) })).sort((x, y) => x.path < y.path ? -1 : x.path > y.path ? 1 : x.lines[0]! - y.lines[0]!);
}

/**
 * Writes what the front end says a declaration has to be, `hp?: i32` for `hp!: i32`, where the scripts still compile with it: a line
 * that reads `hp` as if it were always there is for the developer. What is said then, or null where nothing was written.
 */
function declare(frontend: Frontend, problems: readonly Problem[], ours: ReadonlyMap<string, string>, fixes: Fixed[]): readonly Problem[] | null {
    type Declare = NonNullable<Problem["declare"]>;
    const all = [...new Map(problems.flatMap(p => p.declare && ours.has(p.declare.file) ? [[`${p.declare.file}|${p.declare.line}|${p.declare.column}`, p.declare] as const] : [])).values()];
    const errors = (of: readonly Problem[]) => new Set(of.filter(p => p.code === "PTS0010").map(p => `${p.file}|${p.line}|${p.message}`)), had = errors(problems);
    const tries = (some: readonly Declare[]): readonly Problem[] | null => {
        const before = new Map(frontend.instead), mine: Fixed[] = [];
        if (!fix(some.map(d => ({ code: "", message: "", file: d.file, line: d.line, column: d.column, fix: d })), ours, frontend.instead, mine)) return null;
        const now = frontend.lower({ title: "Game" }).problems;
        if (now.length < problems.length && [...errors(now)].every(e => had.has(e))) {
            fixes.push(...mine);
            return now;
        }
        for (const [name, text] of before) frontend.instead.set(name, text);
        return null;
    };
    if (!all.length) return null;
    const whole = tries(all);
    if (whole || all.length === 1) return whole;
    for (const one of all.slice(0, TRIES)) {
        const now = tries([one]);
        if (now) return now;
    }
    return null;
}

/** Writes each fix that the front end is sure of. False where there is none. */
function fix(problems: readonly Problem[], ours: ReadonlyMap<string, string>, texts: Map<string, string>, fixes: Fixed[]): boolean {
    let any = false;
    const places = problems.filter(p => p.fix && ours.has(p.file)).sort((x, y) => y.line - x.line || y.column - x.column), seen = new Set<string>();
    for (const { file, line, column, fix: { from, to } = { from: "", to: "" } } of places) {
        if (seen.has(`${file}|${line}|${column}`)) continue;
        seen.add(`${file}|${line}|${column}`);
        const text = texts.get(file)!, lines = text.split("\n"), at = lines.slice(0, line - 1).reduce((n, l) => n + l.length + 1, 0) + column - 1;
        if (!text.startsWith(from, at) || from === to) continue;
        texts.set(file, text.slice(0, at) + to + text.slice(at + from.length));
        fixes.push({ file, at: line, what: `${from} to ${to}` });
        any = true;
    }
    for (const name of any ? new Set(places.map(p => p.file)) : []) {
        const text = texts.get(name)!;
        if (!/\bi32\b/.test(text)) continue;
        const file = ts.createSourceFile(name, text, ts.ScriptTarget.Latest, true), own = new Edits(file, text);
        own.type("i32");
        texts.set(name, own.done());
    }
    return any;
}

const lineAt = (file: ts.SourceFile, pos: number | undefined): number => file.getLineAndCharacterOfPosition(pos ?? 0).line + 1;
