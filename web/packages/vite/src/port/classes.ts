// Which classes of the scripts chosen become the match's. One with a tick of its own does, with the classes above and under it.
// One whose tick the match's own code calls (a state, a weapon) stays the plain class it is, as the match holds those. One that
// extends an engine's object is left whole, and one that shows things or runs the page stays the page's.

import ts from "@typescript/typescript6";
import type { Calls } from "./calls.js";
import { Loops } from "./loops.js";
import type { Whole } from "./split.js";
import { isSupers, engineBase, engineClass } from "./units.js";

export const TICKS: readonly string[] = ["update", "tick", "fixedUpdate"];

export interface Made {
    readonly name: string;
    readonly node: ts.ClassDeclaration;
    readonly file: ts.SourceFile;
    /** The project's own class that it extends. */
    above: Made | null;
}

/** A class of the project that extends none of its own, and every one under it: simulated together, or not at all. */
export interface Line {
    readonly top: Made;
    readonly all: readonly Made[];
    /** Their own methods by the names of a tick, those with no body too. */
    readonly ticks: readonly ts.MethodDeclaration[];
}

/** Why a class stays as it is. */
export interface Stays {
    readonly made: Made;
    readonly why: string;
    /** There is something to do about it, and not only to know. */
    readonly todo: boolean;
    /** Where, in the scripts as they were. Where the class is, where that isn't said. */
    readonly at?: ts.Node;
    /** It's a plain class that the match has. */
    readonly isMatchs?: boolean;
}

export interface Chosen {
    readonly ported: readonly Line[];
    /** Those of the scripts chosen that are simulated already. */
    readonly already: readonly Line[];
    readonly stays: readonly Stays[];
    /** Those that extend an engine's object and are a thing of the game's: what may be split (split.ts). */
    readonly things: readonly Line[];
    /** ...and those of them with no tick that nothing of the match's keeps: one is split where its scene pairs it with one that is. */
    readonly beside: readonly Line[];
    /** Who calls a tick from inside the match's classes. */
    readonly loops: Loops;
}

// What shows things, makes sound, asks for keys or runs the page, by the words that games call it and its folder
const SHOWS = new Set("hud ui gui menu menus camera cameras audio sound sounds sfx music input keyboard gamepad pointer render renderer rendering debug particle particles fx vfx effects shader shaders postprocess postprocessing scene scenes app screen overlay controls loader loading button label minimap".split(" "));
const words = (name: string): string[] => name.split(/[^A-Za-z]+|(?<=[a-z])(?=[A-Z])/).map(word => word.toLowerCase());
const shows = (name: string): boolean => words(name).some(word => SHOWS.has(word));

/** What only the page has, by the name of a field's type. */
const PAGES: readonly (readonly [RegExp, string])[] = [[/Camera$/, "a camera"], [/Renderer$/, "a renderer"], [/^AudioListener$/, "an audio listener"], [/^HTML\w*Element$/, "a part of the page"], [/^AudioContext$/, "the page's sound"]];
/** What asks for the page's next frame: the loop that runs it all. */
const LOOPS: ReadonlySet<string> = new Set(["requestAnimationFrame", "setAnimationLoop"]);
/** An engine's objects that are the page's alone, and no thing of a game's. */
const SCREENS = /(?:^|\.)(?:Scene|Game|Application|\w*Camera|\w*Renderer)$/;
/** The engines by the folders of their packages, as they are called. */
const ENGINES: readonly (readonly [RegExp, string])[] = [[/[\\/](?:phaser)[\\/]/i, "Phaser"], [/[\\/](?:@types[\\/])?three[\\/]/, "Three.js"], [/[\\/](?:@pixi[\\/]|pixi)/, "PixiJS"], [/[\\/](?:@babylonjs[\\/]|babylonjs)/, "Babylon.js"]];

export const a = (name: string): string => `${/^[AEIOU]/i.test(name) ? "an" : "a"} ${name}`;

const isSimulated = (node: ts.ClassLikeDeclaration | ts.InterfaceDeclaration): boolean => node.name?.text === "Simulated" && /[\\/]cheetah[\\/]/.test(node.getSourceFile().fileName);

/** Each class of `sources`, with those of its line. */
export function linesOf(checker: ts.TypeChecker, sources: readonly ts.SourceFile[]): readonly Line[] {
    const made = new Map<ts.Node, Made>();
    for (const file of sources) for (const node of file.statements) if (ts.isClassDeclaration(node) && node.name) made.set(node, { name: node.name.text, node, file, above: null });
    for (const one of made.values()) {
        const base = one.node.heritageClauses?.find(c => c.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
        one.above = base ? checker.getTypeAtLocation(base).getSymbol()?.declarations?.map(d => made.get(d)).find(d => d && d !== one) ?? null : null;
    }
    const lines = new Map<Made, Made[]>();
    for (const one of made.values()) {
        const seen = new Set<Made>();
        let top = one;
        while (top.above && !seen.has(top)) seen.add(top), top = top.above;
        (lines.get(top) ?? lines.set(top, []).get(top)!).push(one);
    }
    return [...lines].map(([top, all]) => ({ top, all, ticks: all.flatMap(({ node }) => node.members.filter((m): m is ts.MethodDeclaration => ts.isMethodDeclaration(m)
        && ts.isIdentifier(m.name) && TICKS.includes(m.name.text) && !(ts.getCombinedModifierFlags(m) & ts.ModifierFlags.Static))) }));
}

/** Why `line` is the page's: what it holds, its name or its folder's. Null where nothing says so. */
function pages(checker: ts.TypeChecker, line: Line, at: (file: string) => string): string | null {
    for (const { name, node } of line.all) {
        for (const m of node.members) {
            const held = ts.isPropertyDeclaration(m) ? [m] : ts.isConstructorDeclaration(m) ? m.parameters.filter(p => ts.isParameterPropertyDeclaration(p, m)) : [];
            for (const field of held) {
                const type = checker.getNonNullableType(checker.getTypeAtLocation(field)).getSymbol(), what = type && type.declarations?.some(d => d.getSourceFile().isDeclarationFile) && PAGES.find(([is]) => is.test(type.name));
                if (what) return `${name} holds ${what[1]}, so it stays the page's.`;
            }
        }
    }
    const { name, file } = line.top, loops = (n: ts.Node): boolean => ts.isCallExpression(n) && LOOPS.has((ts.isPropertyAccessExpression(n.expression) ? n.expression.name : n.expression).getText()) || !!ts.forEachChild(n, loops);
    if (line.all.some(one => loops(one.node))) return `${name} runs the page's frames, so it stays the page's.`;
    const reaches = (n: ts.Node): boolean => ts.isIdentifier(n) && n.text === "document" && ts.isPropertyAccessExpression(n.parent) && n.parent.expression === n || !!ts.forEachChild(n, reaches);
    if (line.all.some(one => reaches(one.node))) return `${name} reaches the page's document, so it stays the page's.`;
    if (shows(name)) return `${name} shows things or runs the page, by its name.`;
    return at(file.fileName).split("/").slice(0, -1).some(shows) ? `${name} shows things, by its folder's name.` : null;
}

/** The engine's object that `line` extends: what it's called, and whether it's the page's alone. */
function engines(checker: ts.TypeChecker, line: Line): { readonly is: string; readonly isScreen: boolean } | null {
    const base = line.top.node.heritageClauses?.find(c => c.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
    if (!base) return null;
    const from = engineClass(checker, line.top.node), name = engineBase(checker, line.top.node) ?? base.expression.getText();
    const engine = from && ENGINES.find(([is]) => is.test(from.getSourceFile().fileName))?.[1];
    return { is: `${engine ? `${engine} ` : ""}${name.split(".").at(-1)!}`, isScreen: SCREENS.test(name) };
}

/** What split.ts did, by each class's name in its file (`keyOf`): those it made the match's, and why another stays whole. */
export interface Parted {
    readonly done: ReadonlySet<string>;
    readonly whole: ReadonlyMap<string, Whole>;
    /** The name of the field that has the sprite. */
    readonly sprites: ReadonlyMap<string, string>;
}

export const keyOf = (one: Made): string => `${one.file.fileName}|${one.name}`;

/** `chosen`: the scripts named and those found in a folder, where one that shows things stays plain. `at`: a file's path in the project. */
export function choose(checker: ts.TypeChecker, lines: readonly Line[], calls: Calls, chosen: ReadonlyMap<string, "named" | "found">, at: (file: string) => string, parted?: Parted): Chosen {
    const stays: Stays[] = [], ported: Line[] = [], already: Line[] = [], things: Line[] = [], beside: Line[] = [], lineOf = new Map<ts.Node, Line>(lines.flatMap(line => line.all.map(one => [one.node, line] as const)));
    const isNamed = (line: Line) => line.all.some(one => chosen.get(one.file.fileName) === "named"), isChosen = (line: Line) => line.all.some(one => chosen.has(one.file.fileName));
    const hasTick = (line: Line) => line.ticks.some(m => m.body), isFramed = (line: Line) => hasTick(line) || line.all.some(one => one.node.members.some(m => m.name?.getText() === "preUpdate"));
    const base = new Map(lines.map(line => [line, engineClass(checker, line.top.node)])), isOurs = (line: Line) => !!base.get(line) && isSimulated(base.get(line)!);
    const engine = new Map(lines.map(line => [line, isOurs(line) ? null : engines(checker, line)])), page = new Map(lines.map(line => [line, hasTick(line) ? pages(checker, line, at) : null]));
    /** One that seems the page's is asked for by its file's name only where it's the one with a tick there. */
    const ticking = new Map<ts.SourceFile, number>();
    for (const line of lines) if (hasTick(line)) for (const file of new Set(line.all.map(one => one.file))) ticking.set(file, (ticking.get(file) ?? 0) + 1);
    const isAsked = (line: Line) => line.all.some(one => chosen.get(one.file.fileName) === "named" && ticking.get(one.file) === 1);
    /** The classes that are in the match once they're ported: a tick that one of them calls is called there. */
    const isMatch = (line: Line) => isOurs(line) || hasTick(line) && !engine.get(line) && (!page.get(line) || isAsked(line)) && !line.top.node.typeParameters;
    /** A thing of the game's that an engine's object is, as Phaser's sprites with an update: its game part will be the match's, and call what it calls. */
    const isThing = (line: Line) => !!engine.get(line) && !engine.get(line)!.isScreen && hasTick(line);
    const loops = new Loops(calls, new Set(lines.filter(line => isMatch(line) || isThing(line)).flatMap(line => line.ticks)));
    const within = (n: ts.Node): { readonly line: Line; readonly one: Made } | undefined => {
        for (let p: ts.Node | undefined = n; p; p = p.parent) {
            const line = lineOf.get(p);
            if (line) return { line, one: line.all.find(one => one.node === p)! };
        }
        return undefined;
    };
    /** The class of the match's whose tick calls one of `line`'s, and that tick's name. What its page's loop calls is the page's. */
    const inMatch = (line: Line) => (n: ts.Node) => {
        const by = within(n);
        return by && by.line !== line && (isMatch(by.line) || isThing(by.line)) && loops.of(n) !== "page" ? by : undefined;
    };
    const callerOf = (line: Line) => {
        for (const call of new Set(line.ticks.flatMap(m => [...calls.of(m)]))) {
            const by = isSupers(call) ? undefined : inMatch(line)(call);
            if (by) return { ...by, tick: (call.expression as ts.PropertyAccessExpression).name.text };
        }
        return undefined;
    };
    /** Whether a thing with no tick is made, or kept in a field, by the match's own code: `private activeChest?: Chest`. */
    const isKept = (line: Line) => line.all.some(one => calls.made(one.node).some(n => inMatch(line)(n)));
    for (const line of lines.filter(isChosen)) {
        // (Said of the class that was chosen, where that isn't the first of its line: `class Goomba extends Enemy`)
        const { top } = line, made = chosen.has(top.file.fileName) ? top : line.all.find(one => chosen.has(one.file.fileName))!, { name } = made, stay = (why: string, todo = false, isMatchs = false) => stays.push({ made, why, todo, isMatchs }), is = engine.get(line);
        if (isOurs(line)) (parted?.done.has(keyOf(top)) ? ported : already).push(line);
        else if (is?.isScreen) stay(`${name} is ${a(is.is)}, so it stays the page's.`);
        else if (is && (isFramed(line) || isKept(line) || parted?.whole.has(keyOf(top)))) {
            const shown = hasTick(line) && !isAsked(line) ? page.get(line) : null;
            if (shown) stay(ticking.get(top.file) === 1 ? `${shown} Name its file to make it simulated.` : shown);
            else {
                things.push(line);
                const whole = parted?.whole.get(keyOf(top)), one = whole && line.all.find(one => keyOf(one) === keyOf(whole.one));
                if (whole && one) stays.push({ made: one, why: whole.why, todo: true, at: whole.at });
                else stay(`${name} is ${a(is.is)}. Put its game part in a class that extends Simulated.`, true);
            }
        } else if (!hasTick(line)) {
            if (is) beside.push(line);
            const held = line.all.flatMap(one => one.node.members.filter(m => ts.isPropertyDeclaration(m) && TICKS.includes(m.name.getText()) && m.initializer && ts.isFunctionLike(m.initializer)).map(m => ({ one, tick: m.name!.getText() })))[0];
            if (held && (isNamed(line) || !pages(checker, line, at))) stay(`${held.one.name}'s ${held.tick} is a field. Write it as a method: ${held.tick}() { ... }.`, true);
            else if (isNamed(line)) stay(`${name} has no update, tick or fixedUpdate, so it stays as it is.`);
        } else if (top.node.typeParameters) stay(`${name}<${top.node.typeParameters.map(p => p.name.text).join(", ")}> is made for any type, which a simulated class can't be.`);
        else if (page.get(line) && !isAsked(line)) stay(ticking.get(top.file) === 1 ? `${page.get(line)} Name its file to make it simulated.` : page.get(line)!);
        else {
            const caller = callerOf(line), isCalled = line.ticks.some(m => calls.of(m).length);
            const maker = isCalled ? undefined : line.all.flatMap(one => [...calls.made(one.node)]).map(inMatch(line)).find(Boolean);
            if (caller) {
                const { one, line: by, tick } = caller;
                stay(`${one.name} calls its ${tick}, so ${name} stays a plain class.${isChosen(by) || isOurs(by) ? "" : isThing(by) ? ` Put ${one.name}'s game part in a class that extends Simulated.` : ` Port ${at(one.file.fileName)} and it's in the match.`}`, false, isChosen(by) || isOurs(by));
            } else if (maker) stay(`${maker.one.name} makes it and nothing calls its tick, so ${name} stays a plain class.`, false, isChosen(maker.line) || isOurs(maker.line));
            else ported.push(line);
        }
    }
    // What a class that is ported keeps and that has no tick is a plain class of the match's: named, as nothing else says so
    const told = new Set(stays.map(s => s.made));
    for (const line of ported) {
        for (const one of line.all) for (const m of one.node.members) {
            if (!ts.isPropertyDeclaration(m)) continue;
            for (const type of typesIn(checker, checker.getTypeAtLocation(m))) {
                const kept = (type.getSymbol()?.declarations ?? []).map(d => lineOf.get(d)).find(Boolean);
                if (!kept || kept === line || ported.includes(kept) || already.includes(kept) || told.has(kept.top) || engine.get(kept)) continue;
                told.add(kept.top);
                const { name, file } = kept.top, caller = hasTick(kept) ? callerOf(kept) : undefined;
                stays.push({ made: kept.top, ...caller ? { why: `${caller.one.name} calls its ${caller.tick}, so ${name} stays a plain class.`, todo: false, isMatchs: true }
                    : hasTick(kept) && page.get(kept) ? { why: page.get(kept)!, todo: false }
                    : hasTick(kept) ? { why: `${one.name} keeps ${a(name)}, which has a tick of its own. Port ${at(file.fileName)} too.`, todo: true }
                    : { why: `${one.name} keeps it, and it has no tick of its own. ${name} stays a plain class.`, todo: false, isMatchs: true } });
            }
        }
    }
    return { ported, already, stays, things, beside, loops };
}

/** `type`, and what is in it where it's a list, a Map, a Set or one that may be missing. */
function typesIn(checker: ts.TypeChecker, type: ts.Type): readonly ts.Type[] {
    if (type.isUnion()) return type.types.flatMap(t => typesIn(checker, t));
    const held = type.flags & ts.TypeFlags.Object && (type as ts.ObjectType).objectFlags & ts.ObjectFlags.Reference && /^(?:Readonly)?(?:Array|Map|Set)$/.test(type.getSymbol()?.name ?? "");
    return held ? checker.getTypeArguments(type as ts.TypeReference).flatMap(t => typesIn(checker, t)) : [type];
}
