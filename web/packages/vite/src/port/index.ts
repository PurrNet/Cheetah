// `purr port` for TypeScript: ordinary scripts made simulated, as texts. Nothing is written here (cli.ts writes): a port is
// each script as it would be, what was done and why, and what is left.
//
// A class that extends Phaser's own object is parted first (split.ts), and the rest is done to the scripts as that leaves them. Which
// classes become the match's is classes.ts's, and their tick ticks.ts's. What they still need is the front end's own answer:
// the scripts are lowered as they would be, a problem with one certain fix is fixed, and they are lowered again until nothing
// changes. What has no certain fix is left, in the front end's words. A script that can't be read whole is never touched.

import { existsSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import ts from "@typescript/typescript6";
import { Frontend, type Problem } from "../lower/index.js";
import { oneEach } from "../lower/symbols.js";
import { callsOf } from "./calls.js";
import { a, choose, keyOf, linesOf, type Line, type Parted } from "./classes.js";
import { Edits } from "./edits.js";
import { Inputs } from "./inputs.js";
import type { Loops } from "./loops.js";
import { Paces, takes } from "./pace.js";
import { renamed } from "./rename.js";
import { split, type Split } from "./split.js";
import { simulate, ticksOf, type Note } from "./ticks.js";
import { isSupers, Units } from "./units.js";
import { Views, wrap, type View } from "./views.js";

export interface PortChange {
    /** In the script as it would be. */
    readonly line: number;
    readonly step: "split" | "simulated" | "tick" | "view" | "fix";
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

/** How a page asks for its frames. */
const ASKS = /requestAnimationFrame|setInterval|setTimeout|setAnimationLoop/;
/** Where the front end says what a method that is called uses of the page's: "it uses sprite (ship.ts:45), which belongs to the page". */
const USED = /\bit uses \w+ \(([^\s():]+):(\d+)\)/;
const ROUNDS = 40; // More than any script needs: each fixes something, or the port is done
const TRIES = 8; // Declarations tried one by one where they don't compile together
const AGAIN = 6; // Ports without the Views that the front end takes none of, until all that are left are right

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
    /** The project as it's on the disk, and then as it is with its classes parted. */
    const disks = read.program, own = (of: ts.Program) => of.getSourceFiles().filter(f => !f.isDeclarationFile && !/[\\/]node_modules[\\/]/.test(f.fileName));
    let program = disks, checker = oneEach(program.getTypeChecker()), sources = own(program);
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
        return wrong ? [[f.fileName, wrong] as const] : [];
    }));
    const unread = new Set<string>(), sayBroken = (file: ts.SourceFile) => {
        if (unread.has(file.fileName)) return;
        unread.add(file.fileName);
        const wrong = broken.get(file.fileName)!;
        left.push({ path: at(file.fileName), lines: [lineAt(file, wrong.start)], code: "", message: `TypeScript can't read this file: ${ts.flattenDiagnosticMessageText(wrong.messageText, " ")} Fix it, then port again.` });
    };
    for (const name of picked.keys()) if (broken.has(name)) sayBroken(byName.get(name)!);
    /** What a script has on the disk. Null for one that isn't in UTF-8, which would be written as another. */
    const onDisk = new Map<string, string | null>(), textOf = (file: ts.SourceFile): string | null => {
        if (onDisk.has(file.fileName)) return onDisk.get(file.fileName) ?? null;
        const bytes = readFileSync(file.fileName), text = bytes.toString("utf8"), is = Buffer.from(text).equals(bytes) ? text : null;
        if (is === null) left.push({ path: at(file.fileName), lines: [1], code: "", message: "This file isn't written in UTF-8. Save it as UTF-8, then port again." });
        onDisk.set(file.fileName, is);
        return is;
    };
    const isWhole = (file: ts.SourceFile) => !broken.has(file.fileName) && textOf(file) !== null, imports = sources.flatMap(f => f.statements.filter(ts.isImportDeclaration).slice(0, 1)), singles = imports.filter(i => i.moduleSpecifier.getText().startsWith("'")).length;
    const edited = () => {
        const edits = new Map<ts.SourceFile, Edits>();
        return { edits, editsOf: (file: ts.SourceFile) => edits.get(file) ?? edits.set(file, new Edits(file, file.text, singles * 2 > imports.length ? "'" : '"')).get(file)! };
    };
    let lines = linesOf(checker, sources), calls = callsOf(checker, sources), chose = choose(checker, lines, calls, picked, at);
    /** The scripts with their classes parted, and what is said of that, each at its place there. */
    const base = new Map<string, string>(), parting = chose.things.length ? part(chose, lines, { root, checker, calls, isWhole, ...edited() }) : null;
    if (parting) {
        for (const [file, by] of parting.edits) if (by.any) base.set(file.fileName, by.done());
        for (const [name, text] of base) frontend.instead.set(name, text);
        const again = base.size ? frontend.read() : read;
        if ("code" in again) throw new PortError(again.message);
        if (base.size) program = again.program, checker = oneEach(program.getTypeChecker()), sources = own(program), lines = linesOf(checker, sources), calls = callsOf(checker, sources);
        chose = choose(checker, lines, calls, picked, at, parting.parted);
    }
    const { ported, already, stays: kept, loops } = chose, isParted = (line: Line) => parting?.parted.done.has(keyOf(line.top)) === true;
    const there = <T extends { readonly file: ts.SourceFile; readonly at: number }>(of: T, pos = of.at): T => {
        const file = program.getSourceFile(of.file.fileName)!, line = parting!.edits.get(of.file)?.line(pos) ?? lineAt(of.file, pos), start = file.getPositionOfLineAndCharacter(line - 1, 0);
        return { ...of, file, at: start + /^[ \t]*/.exec(file.text.slice(start))![0].length };
    };

    const units = new Units(checker, calls), made = ported.filter(line => {
        const bad = line.all.find(one => broken.has(one.file.fileName));
        if (bad) sayBroken(bad.file);
        return !bad && line.all.every(one => textOf(one.file) !== null);
    });
    const places = renamed(program, checker, sources, calls, [...made, ...already].flatMap(line => line.all.map(one => one.node))).filter(r => r.places.every(p => isWhole(p.at.getSourceFile())));
    const errors = new Map<string, readonly string[]>(), errorsOf = (name: string) => errors.get(name) ?? errors.set(name, disks.getSemanticDiagnostics(byName.get(name)).filter(d => d.category === ts.DiagnosticCategory.Error)
        .map(d => `${name}|${ts.flattenDiagnosticMessageText(d.messageText, "\n")}`)).get(name)!;
    // (What was Phaser's goes on counting as Phaser does)
    const config = ["ts", "js", "mts", "mjs"].map(end => `vite.config.${end}`).find(name => existsSync(`${root}/${name}`)), isPixels = !!config && /\bpixels\s*:\s*true\b/.test(readFileSync(`${root}/${config}`, "utf8")), options = { title: "Game", ...isPixels || parting?.done.length ? { pixels: true } : {} };
    const say = () => frontend.lower(options).problems;
    /** The port with no View for the lines of `plain`, and with each `if` of `whole` in one, what it asks too. */
    const write = (plain: ReadonlySet<ts.Node>, whole: ReadonlySet<ts.Node>) => {
        const { edits, editsOf } = edited(), done = made.map(line => ({ line, ...simulate(line, units, calls, loops, editsOf, checker, isParted(line)) }));
        const before = new Map<string, string>(), why = new Map<string, string>([...parting?.why ?? []].filter(([name]) => !picked.has(name))), names: Note[] = [], views: { readonly view: View; readonly file: ts.SourceFile; readonly what: string }[] = [];
        for (const { from, to, places: all } of places) for (const { at, by } of all) {
            const file = at.getSourceFile(), start = at.getStart(file);
            editsOf(file).put(start, at.end, by);
            names.push({ file, at: start, message: `${from} to ${to}` });
            if (!picked.has(file.fileName)) why.set(file.fileName, `it uses ${from}, which is ${to} now`);
        }
        const drawn = new Views(checker, calls, new Set<ts.Node>([...done.flatMap(({ line, names }) => line.ticks.filter(m => names.has(m.name.getText()))), ...already.flatMap(line => line.all.flatMap(one => one.node.members.filter(isRun)))]),
            new Set([...made, ...already].flatMap(line => line.all.filter(one => isWhole(one.file)).map(one => one.node))), plain, whole, new Map(made.filter(isParted).flatMap(line => line.all.map(one => [one.node, parting!.parted.sprites.get(keyOf(line.top))!] as const)))).plan();
        for (const view of drawn.views) {
            const file = view.lines[0]!.getSourceFile();
            views.push({ view, file, what: wrap(view, editsOf(file)) });
        }
        frontend.instead.clear();
        for (const [name, text] of base) before.set(name, byName.get(name)!.text), frontend.instead.set(name, text);
        for (const [file, own] of edits) {
            if (!own.any) continue;
            before.set(file.fileName, byName.get(file.fileName)!.text);
            frontend.instead.set(file.fileName, own.done());
        }
        for (const line of made) for (const { file } of line.all) {
            if (!picked.has(file.fileName)) why.set(file.fileName, `it's in one line of classes with ${line.all.find(one => picked.has(one.file.fileName))!.name}`);
        }

        // What the front end says of them, and its own fixes
        const known = new Set([...before.keys()].flatMap(errorsOf)), fixes: Fixed[] = [];
        let problems = made.length || already.length ? say() : [];
        for (let round = 0; round < ROUNDS; round++) {
            const next = fix(problems, before, frontend.instead, fixes) ? say() : declare(say, frontend.instead, problems, before, fixes);
            if (!next) break;
            problems = next;
        }
        return { edits, done, before, why, names, views, kept: drawn.left, known, fixes, problems };
    };
    const plain = new Set<ts.Node>(), whole = new Set<ts.Node>();
    let wrote = write(plain, whole);
    for (let again = 0; again <= AGAIN; again++) {
        const isInside = insides(frontend.instead), wrong = wrote.views.flatMap(({ view, file }) => {
            // (With TypeScript's errors of before too: the same lines are taken by a second run)
            const own = wrote.edits.get(file)!, within = (from: number, to: number) => wrote.problems.filter(p => p.file === file.fileName && p.line >= from && p.line <= to && isInside(p));
            const said = within(own.line(view.lines[0]!.getStart(file) - 1), own.line(view.lines.at(-1)!.end));
            if (!said.length) return [];
            const lines = view.lines.filter(l => within(own.line(l.getStart(file)), own.line(l.end - 1)).length);
            return [{ lines: lines.length ? lines : view.lines, isTypes: said.every(p => p.code === "PTS0010") }];
        });
        if (!wrong.length) break;
        for (const { lines, isTypes } of again === AGAIN ? wrote.views.map(one => ({ lines: one.view.lines, isTypes: false })) : wrong) {
            // (What an `if` says may be missing is there only in the same function: the View has the whole of it)
            const first = lines[0]!, asks = ts.isBlock(first.parent) ? first.parent.parent : first.parent;
            if (isTypes && ts.isIfStatement(asks) && !whole.has(asks)) whole.add(asks);
            else for (const line of lines) plain.add(line);
        }
        wrote = write(plain, whole);
    }
    const { edits, done, before, why, names, views, fixes, problems, known } = wrote;
    for (const [name, text] of frontend.instead) {
        const wrong = (ts.createSourceFile(name, text, ts.ScriptTarget.Latest, false) as unknown as { parseDiagnostics: readonly unknown[] }).parseDiagnostics;
        if (wrong.length) throw new PortError(`the porter broke ${at(name)}, so nothing is written. Please report it, with that script.`);
    }

    const lineNow = (file: ts.SourceFile, pos: number) => edits.get(file)?.line(pos) ?? lineAt(file, pos);
    for (const { made, why, todo, at: where } of kept) {
        const of = where ? there({ file: where.getSourceFile(), at: where.getStart() }) : { file: made.file, at: made.node.name!.getStart(made.file) }, path = at(of.file.fileName), line = lineNow(of.file, of.at);
        if (todo) left.push({ path, lines: [line], code: "", message: why });
        else stays.push({ path, line, name: made.name, why });
    }
    const splitsIn = listed(parting?.changes ?? [], c => c.file.fileName), changesIn = listed(done.flatMap(one => one.changes), c => c.file.fileName), namesIn = listed(names, n => n.file.fileName), viewsIn = listed(views, v => v.file.fileName), fixesIn = listed(fixes, f => f.file);
    const files: PortFile[] = [...before].filter(([name, text]) => frontend.instead.get(name) !== text).map(([name]) => ({
        path: at(name), ...disk(textOf(byName.get(name)!)!, frontend.instead.get(name)!), ...why.has(name) ? { broughtIn: why.get(name)! } : {},
        changes: [...splitsIn(name).map(c => ({ line: lineNow(there(c).file, there(c).at), step: "split" as const, what: c.what, why: c.why })),
            ...changesIn(name).map(c => ({ line: lineNow(c.file, c.at), step: c.step, what: c.what, why: c.why })),
            ...[...new Map([...namesIn(name)].sort((x, y) => y.at - x.at).map(n => [n.message, n])).values()].map(n => ({ line: lineNow(n.file, n.at), step: "fix" as const, what: n.message, why: "Simulated has one already" })),
            ...viewsIn(name).map(({ view, file, what }) => ({ line: lineNow(file, view.lines[0]!.getStart(file) - 1), step: "view" as const, what, why: view.always ? "It runs every tick. A @view method shows it every frame." : "It only draws." })),
            ...fixesIn(name).map(f => ({ line: f.at, step: "fix" as const, what: f.what, why: "" }))].sort((x, y) => x.line - y.line),
    }));
    const notes = (all: readonly Note[]) => gathered(all.map(n => ({ path: at(n.file.fileName), lines: [lineNow(n.file, n.at)], code: "", message: n.message })));
    const asked = done.flatMap(one => one.left), placed = (all: Split["left"]) => all.map(n => ({ note: there(n), to: there(n, n.to), drawn: n.drawn && { note: there(n, n.drawn.getStart()), to: there(n, n.drawn.end) } })), isOn = (p: Problem, { note, to }: { readonly note: Note; readonly to: Note }) => {
        // (Or at a call of what has the line)
        const [, name, line] = USED.exec(p.message) ?? [], { fileName } = note.file;
        return [[p.file, p.line] as const, ...name ? [[fileName.endsWith(`/${name}`) ? fileName : "", Number(line)] as const] : []].some(([file, line]) => file === fileName && line >= lineNow(note.file, note.at) && line <= lineNow(to.file, to.at));
    };
    const inView = (at: Note) => viewsIn(at.file.fileName).some(({ view, file }) => lineNow(at.file, at.at) >= lineNow(file, view.lines[0]!.getStart(file)) && lineNow(at.file, at.at) <= lineNow(file, view.lines.at(-1)!.end));
    const problemsIn = listed(problems, p => p.file), callsOfIn = listed(problems.filter(p => USED.test(p.message)), p => USED.exec(p.message)![1]!), baseOf = (file: string) => file.slice(file.lastIndexOf("/") + 1);
    const leftOf = placed(parting?.left ?? []).filter(({ note, drawn }) => !drawn || !inView(note) && [...problemsIn(drawn.note.file.fileName), ...callsOfIn(baseOf(drawn.note.file.fileName))].some(p => isOn(p, drawn))), covered = placed(parting?.covered ?? []), pictures = parting?.done.length ? noPictures(parting, disks, program, calls).filter(n => !leftOf.some(({ note, to }) => note.file.fileName === n.file.fileName && lineNow(n.file, n.at) >= lineNow(note.file, note.at) && lineNow(n.file, n.at) <= lineNow(to.file, to.at))) : [], isShown = new Set(pictures.map(n => `${n.file.fileName}|${lineNow(n.file, n.at)}|TypeScript says: ${n.said}`));
    /** Where the porter says of a split class's line what is left: the front end's word on it is another of the same. */
    const leftIn = listed(leftOf, n => n.note.file.fileName), coveredIn = listed(covered, n => n.note.file.fileName), leftAt = listed(leftOf, n => baseOf(n.note.file.fileName)), hidden = listed(parting?.hidden ?? [], h => h.one.file.fileName), isPictures = new Set(pictures.map(n => `${n.file.fileName}|${lineNow(n.file, n.at)}`));
    const isSplits = (p: Problem) => [...leftIn(p.file), ...coveredIn(p.file), ...leftAt(USED.exec(p.message)?.[1] ?? "")].some(n => isOn(p, n))
        || p.code === "PTS0002" && /has no simulated field/.test(p.message) && isPictures.has(`${p.file}|${p.line}`)
        || p.code === "PTS0010" && isShown.has(`${p.file}|${p.line}|${p.message}`)
        || hidden(p.file).some(({ name }) => new RegExp(`\\b(?:uses?|sets?|holds?|reads?|keeps?) ${name}\\b|^${name} (?:belongs to the page|is this machine's|changes while the game runs)`).test(p.message));
    const toFirst = parting?.done[0]?.top, first = toFirst && there({ file: toFirst.file, at: toFirst.node.name!.getStart() });
    if (parting?.done.length && !isPixels) left.push({ path: config ?? at(parting.done[0]!.top.file.fileName), lines: [config ? Math.max(1, readFileSync(`${root}/${config}`, "utf8").split("\n").findIndex(l => /\bpurr\(/.test(l)) + 1) : lineNow(first!.file, first!.at)], code: "",
        message: `The match counts in meters, with y up. Write purr({ pixels: true }) in ${config ?? "your Vite config"}.` });
    const saidAt = new Set(problems.filter(p => p.code !== "PTS0010").map(p => `${p.file}|${p.line}`));
    const page = pages([...done.map(({ line, names }) => ({ line, names, isParted: isParted(line) })), ...already.map(line => ({ line, names: ticksOf(line, calls, loops) }))], calls, loops, new Paces(checker, calls, units))
        .filter(n => !n.ifUnsaid || !saidAt.has(`${n.file.fileName}|${lineNow(n.file, n.at)}`));
    const inputs = new Inputs(checker, calls), devices = devicesOf([...made, ...already, ...kept.filter(k => k.isMatchs).map(k => lines.find(line => line.all.includes(k.made))!)], inputs);
    /** Whether the porter has said of the line with `n` that it's a timer or the like, in a class that it split. */
    const isSaid = (n: ts.Node) => leftIn(n.getSourceFile().fileName).some(({ note, to }) => lineAt(note.file, note.at) <= lineAt(note.file, n.getStart()) && lineAt(to.file, to.at) >= lineAt(note.file, n.getStart()));
    const frames = framesOf([...done.map(({ line, names }) => ({ line, names })), ...already.map(line => ({ line, names: ticksOf(line, calls, loops) }))], calls, loops, isSaid), isFrames = new Set(frames.map(n => `${n.file.fileName}|${lineNow(n.file, n.at)}`));
    const handed = handedOf([...done.map(({ line, names }) => ({ line, names })), ...already.map(line => ({ line, names: ticksOf(line, calls, loops) }))], checker, sources);
    left.push(...notes(leftOf.map(l => l.note)), ...notes(pictures.filter(n => n.message)), ...notes(asked), ...notes(wrote.kept), ...notes(page), ...notes(devices.map(d => d.note)), ...notes(frames), ...notes(handed));
    for (const { by } of devices) {
        const i = by ? stays.findIndex(s => s.path === at(by.getSourceFile().fileName) && s.name === by.name?.text) : -1;
        if (i >= 0) stays.splice(i, 1); // (Which has to be something else)
    }
    /** Whether the front end's word on a place says less than that what's there is a player's input. */
    const isDevices = (p: Problem) => devices.some(({ note, name, type, by, cls }) => by && p.file === by.getSourceFile().fileName && p.line >= lineAt(by.getSourceFile(), by.getStart()) && p.line <= lineAt(by.getSourceFile(), by.end)
        || p.file === note.file.fileName && (p.line === lineNow(note.file, note.at) && (p.message.includes(`take ${name}`) || p.message.startsWith(`${type} isn't supported`) || type.startsWith("{") && p.message.startsWith("The match can't have this type."))
            || p.line >= lineNow(note.file, cls.getStart()) && p.line <= lineNow(note.file, cls.end) && new RegExp(`(?:\\b(?:uses?|set|hold|read) ${name}\\b|^${name} (?:belongs to the page|is this machine's|changes while the game runs))`).test(p.message)));
    const isKept = new Set(wrote.kept.map(n => `${n.file.fileName}|${lineNow(n.file, n.at)}`)), isCalls = new Set(page.map(n => `${n.file.fileName}|${lineNow(n.file, n.at)}`));
    const typescript: PortLeft[] = [], ofOurs = new Set([...made, ...already].flatMap(line => line.all.map(one => one.file.fileName)));
    for (const p of problems) {
        const said = { path: at(p.file), lines: [p.line], code: p.code, message: p.message };
        if (!ofOurs.has(p.file) && !before.has(p.file) && made.length === 0) continue;
        if (p.code === "PTS0004" && asked.some(n => n.file.fileName === p.file && lineNow(n.file, n.at) === p.line && p.message.startsWith(`@simulate can't take ${n.name}:`))) continue; // (Said in the porter's words)
        if (isDevices(p) || isSplits(p)) continue;
        if (isKept.has(`${p.file}|${p.line}`) && /@view|View\(/.test(p.message)) continue; // (Which a View would be wrong for)
        if (isFrames.has(`${p.file}|${p.line}`) && (p.code === "PTS0001" || ASKS.test(p.message))) continue; // (A type that no field of the match has, and how to ask for frames)
        if (isCalls.has(`${p.file}|${p.line}`) && (p.code === "PTS0007" || ASKS.test(p.message))) continue;
        if (p.code !== "PTS0010" && frames.some(({ loop, file }) => loop && p.file === file.fileName && p.line >= lineNow(file, loop.getStart(file)) && p.line <= lineNow(file, loop.end))) continue; // (All of it is the page's)
        if (p.code === "PTS0010" && /^TypeScript says: Expected \d+ arguments?, but got/.test(p.message) && isCalls.has(`${p.file}|${p.line}`)) continue; // (Of a call that goes)
        if (p.code === "PTS0010" && /^TypeScript says: Cannot assign to '\w+' because it is a read-only/.test(p.message) && problemsIn(p.file).some(q => q.line === p.line && q.message.startsWith("Can't set a field of"))) continue; // (The same, and how to)
        const was = `${p.file}|${p.message.replace(/^TypeScript says: /, "")}`;
        (p.code === "PTS0010" && (known.has(was) || byName.has(p.file) && errorsOf(p.file).includes(was)) ? typescript : left).push(said);
    }
    const steps = gathered(done.flatMap(one => one.steps).map(n => ({ path: at(n.file.fileName), lines: [lineNow(n.file, n.at)], code: "", message: "These lines run once a tick now. Check their speed." })));
    return { root, files, stays, check: steps, left: gathered(left), typescript: gathered(typescript) };
}

/** What the parting of classes does to the scripts, by their files as they are on the disk. */
interface Parting extends Omit<Split, "why" | "whole" | "sprites"> {
    readonly edits: ReadonlyMap<ts.SourceFile, Edits>;
    readonly parted: Parted;
    /** Files that weren't chosen, and why they're here. */
    readonly why: ReadonlyMap<string, string>;
}

/** Parts each of `chose`'s things that can be. */
function part(chose: ReturnType<typeof choose>, lines: readonly Line[], given: { readonly root: string; readonly checker: ts.TypeChecker; readonly calls: ReturnType<typeof callsOf>; readonly isWhole: (file: ts.SourceFile) => boolean; readonly edits: ReadonlyMap<ts.SourceFile, Edits>; readonly editsOf: (file: ts.SourceFile) => Edits }): Parting {
    const isMatchs = new Set(chose.stays.filter(s => s.isMatchs).map(s => s.made)), others = [...chose.ported, ...chose.already, ...lines.filter(line => line.all.some(one => isMatchs.has(one)))].flatMap(line => [...line.all]).filter(one => given.isWhole(one.file));
    const made = split(chose.things, { ...given, others, beside: chose.beside });
    return { ...made, edits: given.edits, parted: { done: new Set(made.done.map(line => keyOf(line.top))), whole: new Map([...made.whole].map(([top, why]) => [keyOf(top), why])), sprites: new Map([...made.sprites].map(([top, name]) => [keyOf(top), name])) },
        why: new Map([...given.edits].filter(([, own]) => own.any).map(([file]) => [file.fileName, made.why.get(file) ?? `it uses ${made.done.map(line => line.top.name).join(", ")}`])) };
}

/** Where the page asks a class that was split for what its sprite has now: what TypeScript says of `program` and didn't of `disks`. */
function noPictures(parting: Parting, disks: ts.Program, program: ts.Program, calls: ReturnType<typeof callsOf>): readonly (Note & { readonly said: string })[] {
    const names = new Map(parting.done.flatMap(line => line.all.map(one => [one.name, line.top] as const))), files = new Set([...names.keys()].flatMap(name => calls.named(name).map(n => n.getSourceFile()))), all: (Note & { readonly said: string })[] = [];
    const errors = (of: ts.Program, name: string) => of.getSemanticDiagnostics(of.getSourceFile(name)).map(d => ({ d, text: ts.flattenDiagnosticMessageText(d.messageText, "\n") }));
    for (const file of files) {
        const had = new Set(errors(disks, file.fileName).map(e => e.text));
        for (const { d, text } of errors(program, file.fileName)) {
            const name = had.has(text) ? undefined : text.match(/[\w$]+/g)?.find(word => names.has(word));
            // (The page can't make one either, which is said of it)
            const isMade = name && ts.forEachChild(file, function look(n): true | undefined { return n.pos <= d.start! && n.end >= d.start! + d.length! ? ts.isNewExpression(n) && n.getStart() === d.start ? true : ts.forEachChild(n, look) : undefined; });
            if (name) all.push({ file, at: d.start!, said: text, message: isMade ? "" : `${name} isn't a Phaser object any more. Use its sprite or its position.` });
        }
    }
    return all;
}

/** Whether the match runs `m` of a class that is simulated already: marked, and not as the page's. */
function isRun(m: ts.ClassElement): boolean {
    return ts.isMethodDeclaration(m) && !!ts.getDecorators(m)?.length && !ts.getDecorators(m)!.some(d => /^@(?:view|viewCall|local)\b/.test(d.getText()));
}

/** What is written, with the mark that some editors start a file with where it had one: TypeScript reads it without. */
function disk(before: string, after: string): { readonly before: string; readonly after: string } {
    return { before, after: before.startsWith("\uFEFF") ? `\uFEFF${after}` : after };
}

/** `all` by the file that each is in. */
function listed<T>(all: readonly T[], fileOf: (one: T) => string): (name: string) => readonly T[] {
    const by = new Map<string, T[]>();
    for (const one of all) (by.get(fileOf(one)) ?? by.set(fileOf(one), []).get(fileOf(one))!).push(one);
    return name => by.get(name) ?? [];
}

/** The page's loop that one of `lines`' classes has in a field, `loop = () => { ...; requestAnimationFrame(this.loop); }`, and where it's started. */
function framesOf(lines: readonly { readonly line: Line; readonly names: ReadonlySet<string> }[], calls: ReturnType<typeof callsOf>, loops: Loops, isSaid: (n: ts.Node) => boolean): readonly (Note & { readonly loop?: ts.Node })[] {
    return lines.flatMap(({ line, names }) => line.all.flatMap(({ node, name, file }) => node.members.flatMap(m => {
        const own = ts.isPropertyDeclaration(m) ? m.initializer : ts.isMethodDeclaration(m) && !names.has(m.name.getText(file)) ? m : undefined;
        if (!own || !ts.isFunctionLike(own) || !loops.isLoop(own)) return [];
        const message = `${m.name!.getText(file)} asks for the page's frames. Move it out of ${name}.`;
        const starts = calls.handed(own).filter(use => takes(use) && ts.findAncestor(use, n => n === node) && !ts.findAncestor(use, n => n === own));
        return starts.some(isSaid) ? [] : [{ file, at: m.name!.getStart(file), message, loop: m }, ...starts.map(at => ({ file, at: at.getStart(file), message }))];
    })));
}

/** What a tick of `lines` is handed by the page and gets no more: another of the match's objects, which no object of its own class has in it too (defineEntity). */
function handedOf(lines: readonly { readonly line: Line; readonly names: ReadonlySet<string> }[], checker: ts.TypeChecker, sources: readonly ts.SourceFile[]): readonly Note[] {
    const ours = new Map<ts.Node, string>(lines.flatMap(({ line }) => line.all.map(one => [one.node, one.name] as const))), bundles: string[] = [];
    const look = (n: ts.Node): void => {
        if (ts.isCallExpression(n) && n.expression.getText() === "defineEntity") bundles.push(n.getText());
        else ts.forEachChild(n, look);
    };
    for (const f of sources) if (f.text.includes("defineEntity")) look(f);
    const isBeside = (a: string, b: string) => bundles.some(text => [a, b].every(name => new RegExp(`\\b${name}\\b`).test(text)));
    return lines.flatMap(({ line, names }) => line.ticks.filter(m => names.has(m.name.getText())).flatMap(m => m.parameters.flatMap(p => {
        const of = checker.getNonNullableType(checker.getTypeAtLocation(p)).symbol?.valueDeclaration, name = of && ours.get(of), cls = (m.parent as ts.ClassDeclaration).name!.text;
        return !name || isBeside(cls, name) ? [] : [{ file: m.getSourceFile(), at: p.getStart(), message: `The match hands ${m.name.getText()} no ${name}. Loop over ${name}.findAll() instead.` }];
    })));
}

/** What is said of a field or a parameter that has a device's, and where: by its name, its type's words and the class it's in. */
interface DeviceNote {
    readonly note: Note;
    readonly name: string;
    readonly type: string;
    readonly by: ts.ClassLikeDeclaration | null;
    readonly cls: ts.ClassDeclaration;
}

/** What `lines`' classes have of this machine's devices: in a field, handed to their constructor or a tick, or a variable of the page's that they read. */
function devicesOf(lines: readonly Line[], inputs: Inputs): readonly DeviceNote[] {
    const ours = new Set<ts.Node>(lines.flatMap(line => line.ticks.length ? line.all.map(one => one.node) : [])), all: DeviceNote[] = [];
    for (const line of lines) for (const { node, file } of line.all) {
        const say = (at: ts.Node, name: string, type: string, device: ReturnType<Inputs["of"]>) => {
            if (!device || device.by && ours.has(device.by)) return;
            all.push({ name, type, by: device.by, cls: node, note: { file, at: at.getStart(file), message: device.by ? `${device.name} reads this machine's ${device.is}. Make it a class that extends Input.`
                : `${device.name} holds this machine's ${device.is}. Put it in a class that extends Input.` } });
        };
        for (const m of node.members) {
            const held = ts.isPropertyDeclaration(m) ? [m] : ts.isConstructorDeclaration(m) || ts.isMethodDeclaration(m) && line.ticks.includes(m) ? m.parameters : [];
            for (const one of held) say(one, one.name.getText(file), one.type?.getText(file) ?? "", inputs.of(one));
        }
        for (const { at, device } of inputs.readIn(node)) say(at, at.text, "", device);
    }
    return all;
}

/** What a page does, and whether it's only said where the front end says nothing of the line. */
interface PageNote extends Note {
    readonly ifUnsaid?: true;
}

/** What the page does that the match does now: its calls of a tick, in a loop that one of the match's classes has too, and the objects it makes. */
function pages(lines: readonly { readonly line: Line; readonly names: ReadonlySet<string>; readonly isParted?: boolean }[], calls: ReturnType<typeof callsOf>, loops: Loops, paces: Paces): readonly PageNote[] {
    const ours = new Set<ts.Node>(lines.flatMap(({ line }) => line.all.map(one => one.node))), isPage = (n: ts.Node) => !ts.findAncestor(n, p => ours.has(p)) || loops.of(n) === "page", all: PageNote[] = [];
    // (Once for a call of several, `thing.update(dt)`: by the first that has the tick)
    const said = new Set<ts.Node>();
    for (const { line, names, isParted } of lines) {
        const first = line.ticks.filter(m => names.has(m.name.getText())).sort((x, y) => depth(line, x) - depth(line, y));
        for (const m of first) for (const call of [...calls.of(m), ...calls.handed(m).filter(takes)]) {
            // (One that was split is an object of the match's by itself, and no part of what calls it)
            const isCall = ts.isCallExpression(call), isSure = !isCall || isPage(call) || !!isParted && !ts.findAncestor(call, n => line.all.some(one => one.node === n));
            if (said.has(call) || isCall && isSupers(call) || !isSure && loops.of(call)) continue;
            said.add(call);
            const name = m.name.getText(), pace = line.ticks.some(t => t.name.getText() === name && isTimed(t)) ? null : isCall ? paces.of(call) : paces.given(call), other = pace && `, not ${pace.ms === null ? "only now and then" : `every ${Math.round(pace.ms)} ms`}`;
            const on = isCall ? call.expression : call;
            all.push({ file: call.getSourceFile(), at: ts.isPropertyAccessExpression(on) ? on.name.getStart() : call.getStart(), ...isSure ? {} : { ifUnsaid: true as const },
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

/** Whether a problem of `texts` is in a View, and not beside one on its line: `{ this.setVelocityX(1); this.flipX = true; }`. */
function insides(texts: ReadonlyMap<string, string>): (p: Problem) => boolean {
    const files = new Map<string, ts.SourceFile>();
    return ({ file: name, line, column }) => {
        const file = files.get(name) ?? files.set(name, ts.createSourceFile(name, texts.get(name) ?? "", ts.ScriptTarget.Latest, false)).get(name)!, starts = file.getLineStarts();
        if (line > starts.length) return true;
        const pos = starts[line - 1]! + column - 1, look = (n: ts.Node): boolean => n.getStart(file) <= pos && pos < n.end && (ts.isCallExpression(n) && /^(?:Purr)?View$/.test(n.expression.getText(file)) || !!ts.forEachChild(n, look));
        return look(file);
    };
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
function declare(say: () => readonly Problem[], texts: Map<string, string>, problems: readonly Problem[], ours: ReadonlyMap<string, string>, fixes: Fixed[]): readonly Problem[] | null {
    type Declare = NonNullable<Problem["declare"]>;
    const all = [...new Map(problems.flatMap(p => p.declare && ours.has(p.declare.file) ? [[`${p.declare.file}|${p.declare.line}|${p.declare.column}`, p.declare] as const] : [])).values()];
    const errors = (of: readonly Problem[]) => new Set(of.filter(p => p.code === "PTS0010").map(p => `${p.file}|${p.line}|${p.message}`)), had = errors(problems);
    const tries = (some: readonly Declare[]): readonly Problem[] | null => {
        const before = new Map(texts), mine: Fixed[] = [];
        if (!fix(some.map(d => ({ code: "", message: "", file: d.file, line: d.line, column: d.column, fix: d })), ours, texts, mine)) return null;
        const now = say();
        if (now.length < problems.length && [...errors(now)].every(e => had.has(e))) {
            fixes.push(...mine);
            return now;
        }
        for (const [name, text] of before) texts.set(name, text);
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
