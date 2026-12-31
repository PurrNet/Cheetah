/**
 * Small functions that a method makes and calls itself, `const twice = (x: number) => x * 2;`: read as methods of its
 * class (rewritten.ts), `twice(3)` as `this.run_twice(3)`. What one reads of the variables around it is given to it at
 * each call, as they are then: that is what TypeScript's has too, as long as it sets none of them. One that can't be
 * read so stays where it is, and is refused there with what `cannot` says.
 */
import ts from "@typescript/typescript6";
import { writes } from "./effects.js";
import { type Gives } from "./gives.js";
import { type ModuleFunctions, type Outer } from "./modules.js";
import { type Objects } from "./objects.js";
import { type Rests } from "./rests.js";
import { saysThis } from "./outside.js";
import { returnsOf } from "./sharing.js";
import { Whole, WHOLE, type Given } from "./whole.js";

export type Func = ts.ArrowFunction | ts.FunctionExpression | ts.FunctionDeclaration;
/** What makes one of its own: a class's method, or a function outside the classes. */
type Member = ts.ClassElement | Outer;
type Made = (ts.VariableDeclaration & { readonly name: ts.Identifier }) | (ts.FunctionDeclaration & { readonly name: ts.Identifier });

export interface Lifted {
    readonly f: Outer;
    /** Its own name, and the method's. */
    readonly own: ts.Identifier;
    readonly name: string;
    /** What it's called on: the object, its class, or nothing where it's outside the classes too. */
    readonly on: "this" | "class" | null;
    /** What it's given of the variables around it, with the type of each. */
    readonly given: readonly { readonly name: string; readonly type: string }[];
    /** The constants it reads as what they are: `const w = 8;`. */
    readonly constants: ReadonlyMap<ts.Symbol, string>;
    /** Its parameters that every call gives a whole number. */
    readonly wholes: ReadonlySet<ts.ParameterDeclaration>;
    /** What it gives back: null for nothing. */
    readonly gives: string | null;
}

/** Why a function can't be read as a method, and where to say so. `said` is empty where another line says it. */
interface Cannot {
    readonly at: ts.Node;
    readonly said: string;
}

/** Before the name of a method that was one of these. */
const MADE = "/*purr:made*/";
const I32 = 'import("@purrnet/cheetah").i32';
const LISTS: ReadonlySet<string> = new Set(["push", "pop", "shift", "unshift", "splice", "sort", "reverse", "fill", "set", "add", "delete", "clear"]);

/** Whether the method `member` was a function that another method makes. */
export function wasMade(member: ts.Node): boolean {
    const name = ts.isMethodDeclaration(member) ? member.name : undefined;
    return !!name && name.getSourceFile().text.slice(member.pos, name.getStart()).includes(MADE);
}

/** What a list's method gives its function, the item and its place: `reduce` has what it has so far ahead of them, and `sort` two items. */
const HANDS: ReadonlyMap<string, number> = new Map([...["filter", "map", "some", "every", "find", "findIndex", "findLast", "findLastIndex", "forEach", "sort", "toSorted"].map((n): [string, number] => [n, 2]), ["reduce", 3]]);

export function madeText(l: Lifted): string {
    return ` ${MADE}${l.on === "class" ? "static " : l.on ? "" : "function "}${l.name}(`;
}

/** The function that a variable or a function's own line makes. */
export function functionOf(made: ts.Node | undefined): Func | null {
    if (!made) return null;
    if (ts.isFunctionDeclaration(made)) return made.name && made.body ? made : null;
    let of = ts.isVariableDeclaration(made) && ts.isIdentifier(made.name) ? made.initializer : undefined;
    while (of && (ts.isParenthesizedExpression(of) || ts.isAsExpression(of) || ts.isSatisfiesExpression(of))) of = of.expression;
    return of && (ts.isArrowFunction(of) || ts.isFunctionExpression(of)) ? of : null;
}

/** What a function's own first line says in the match: which of its parameters are whole numbers, and what it gives. */
export type Head = Pick<Lifted, "wholes"> & { readonly gives: string | null | undefined };

export class LocalFunctions {
    private readonly known = new Map<ts.Node, Lifted | Cannot>();
    private readonly heads = new Map<Outer, Head>();
    /** Those being looked at, which another of them may call. */
    private readonly busy = new Set<Func>();
    readonly whole: Whole;

    /** `isTaken`: whether a method can't be named so. `modules`: the functions outside the classes, and `reached` those that simulated code calls. */
    constructor(private readonly checker: ts.TypeChecker, private readonly isTaken: (name: string) => boolean = () => false,
                readonly modules: ModuleFunctions | null = null, readonly reached: ReadonlySet<Outer> = new Set(), private readonly objects: Objects | null = null, private readonly rests: Rests | null = null,
                private readonly methods: Gives | null = null) {
        this.whole = new Whole(checker, undefined, p => this.givenTo(p), runs => this.givenBack(runs), undefined, runs => runs.type ?? methods?.said(runs));
    }

    /** Where the code names the function `f`: null for one that isn't read here. */
    private usesOf(f: ts.Node): readonly ts.Expression[] | null {
        if (this.reached.has(f as Outer)) return this.modules!.uses(f as Outer);
        const made = ts.isArrowFunction(f) || ts.isFunctionExpression(f) || ts.isFunctionDeclaration(f) ? madeFor(f) : undefined;
        const member = made && functionOf(made) === f ? this.memberOf(f) : null;
        return member && this.uses((made as Made).name, member);
    }

    /** What all the calls of a function that a method makes, or that is outside the classes, give its parameter `p`. */
    private givenTo(p: ts.ParameterDeclaration): readonly Given[] | null {
        const f = p.parent as Outer, uses = this.usesOf(f), at = f.parameters.indexOf(p);
        if (!uses) return null;
        const all = uses.flatMap((u): readonly (Given | undefined)[] => {
            const list = this.listGiven(u, f);
            if (!list) return [ts.isCallExpression(u.parent) && u.parent.expression === u ? u.parent.arguments[at] ?? p.initializer : undefined];
            const { name: { text }, expression } = list.expression as ts.PropertyAccessExpression, item = { itemOf: expression };
            if (text === "sort" || text === "toSorted") return [item];
            if (text !== "reduce") return [at ? "place" : item];
            return at ? [at === 1 ? item : "place"] : [list.arguments[1] ?? item, ...returnsOf(f)];
        });
        return all.every(e => e !== undefined) ? [...all, ...p.initializer ? [p.initializer] : []] : null;
    }

    /** What such a function gives back, or a method that says no type, where that is a number each time. One list for each. */
    private givenBack(runs: ts.Node): readonly ts.Expression[] | null {
        let back = this.backs.get(runs);
        if (back === undefined) {
            const all = this.methods?.back(runs) ?? this.backOf(runs), type = all?.length ? this.checker.getNonNullableType(this.checker.getSignatureFromDeclaration(runs as Outer)!.getReturnType()) : null;
            const of = type && this.checker.isArrayType(type) ? this.checker.getTypeArguments(type as ts.TypeReference)[0]! : type;
            this.backs.set(runs, back = of && (of.isUnion() ? of.types : [of]).every(t => t.flags & ts.TypeFlags.NumberLike) ? all : null);
        }
        return back;
    }
    private readonly backs = new Map<ts.Node, readonly ts.Expression[] | null>();

    private backOf(runs: ts.Node): readonly ts.Expression[] | null {
        if (!ts.isArrowFunction(runs) && !ts.isFunctionExpression(runs) && !ts.isFunctionDeclaration(runs) && !ts.isMethodDeclaration(runs) || runs.type && !this.isPlain(runs.type)) return null;
        return this.usesOf(runs) ? returnsOf(runs) : null;
    }

    /** `this.list.filter(odd)`, whose method gives the function that `use` names all that it takes. */
    private listGiven(use: ts.Expression, f: Outer): ts.CallExpression | null {
        const call = use.parent;
        if (!ts.isCallExpression(call) || call.arguments[0] !== use || !ts.isPropertyAccessExpression(call.expression)) return null;
        const { name: { text }, expression } = call.expression, { length } = f.parameters;
        if (length > (HANDS.get(text) ?? -1) || f.parameters.some(p => p.dotDotDotToken)) return null;
        const of = this.checker.getNonNullableType(this.checker.getTypeAtLocation(expression)), kind = of.getSymbol()?.getName().replace(/^Readonly/, "");
        return this.checker.isArrayType(of) || text === "forEach" && (kind === "Map" || kind === "Set" && length < 2) ? call : null;
    }

    /** The function that `node` gives a list's method by its name. */
    handed(node: ts.Identifier | ts.PropertyAccessExpression): Lifted | null {
        if (!ts.isCallExpression(node.parent) || node.parent.arguments[0] !== node) return null;
        const found = ts.isIdentifier(node) && this.of(this.checker.getSymbolAtLocation(node)?.valueDeclaration) || this.outer(node);
        return found && this.listGiven(node, found.f) ? found : null;
    }

    /** The function outside the classes that `node` names, called as it's named there. */
    private outer(node: ts.Identifier | ts.PropertyAccessExpression): Lifted | null {
        const f = this.modules?.of(node);
        // (`list.map(Tools.half)` calls it on nothing, so one that asks for `this` hasn't it)
        return f && this.reached.has(f) && !saysThis(f) ? { f, own: ts.isIdentifier(node) ? node : node.name as ts.Identifier, name: flat(node.getText()), on: null, given: [], constants: new Map(), wholes: new Set(), gives: null } : null;
    }

    /** What the first line of the function `f` outside the classes says in the match. `gives` is undefined where it says that itself, or can't be told. */
    head(f: Outer): Head {
        let head = this.heads.get(f);
        if (!head) {
            const isAsync = !!f.modifiers?.some(m => m.kind === ts.SyntaxKind.AsyncKeyword), gives = f.type || f.asteriskToken || isAsync ? undefined : this.gives(f, this.usesOf(f)!);
            this.heads.set(f, head = { wholes: this.wholesOf(f), gives });
        }
        return head;
    }

    private wholesOf(f: Outer): ReadonlySet<ts.ParameterDeclaration> {
        return new Set(f.parameters.filter(p => ts.isIdentifier(p.name) && !p.dotDotDotToken && (!p.type || this.isPlain(p.type)) && this.whole.isVariable(this.checker.getSymbolAtLocation(p.name), false)));
    }

    /** Whether `f` says that it gives a number, which is a whole one each time. */
    isWhole(f: Outer): boolean {
        return !!f.type && this.isPlain(f.type) && this.givesWhole(f);
    }

    /** The type of a parameter that says none, as TypeScript has it from what is around the function. */
    typeOfParameter(p: ts.ParameterDeclaration): string | null {
        const type = this.checker.getTypeAtLocation(p);
        return type.flags & ts.TypeFlags.Any ? null : this.written(type, p);
    }

    /** What the function `made` is read as, or null. */
    of(made: ts.Node | undefined): Lifted | null {
        const found = this.look(made);
        return found && "f" in found ? found : null;
    }

    /** Why it can't be. */
    cannot(made: ts.Node): Cannot | null {
        const found = this.look(made);
        return found && "at" in found ? found : null;
    }

    /** Whether only functions that are read as methods, which have what it is, read the constant that `d` makes: `const w = 8;`. */
    isPutIn(d: ts.VariableDeclaration): boolean {
        const symbol = ts.isIdentifier(d.name) ? this.checker.getSymbolAtLocation(d.name) : undefined, member = this.memberOf(d);
        if (!symbol || !member || !literalOf(symbol)) return false;
        const has = (n: ts.Node): boolean => n !== member && ((ts.isArrowFunction(n) || ts.isFunctionExpression(n) || ts.isFunctionDeclaration(n))
            && !!this.of(madeFor(n))?.constants.has(symbol) || has(n.parent));
        const uses = this.uses(d.name as ts.Identifier, member);
        return uses.length > 0 && uses.every(u => has(u.parent));
    }

    /** The one that `node` calls. */
    called(node: ts.CallExpression): Lifted | null {
        return ts.isIdentifier(node.expression) ? this.of(this.checker.getSymbolAtLocation(node.expression)?.valueDeclaration) : null;
    }

    private look(made: ts.Node | undefined): Lifted | Cannot | null {
        const f = functionOf(made), member = f && this.memberOf(f);
        if (!f || !member || !made) return null;
        let known = this.known.get(made);
        if (!known) {
            this.busy.add(f);
            this.known.set(made, known = this.lift(made as Made, f, member));
            this.busy.delete(f);
        }
        return known;
    }

    private lift(made: Made, f: Func, member: Member): Lifted | Cannot {
        const own = made.name, name = own.text, say = (at: ts.Node, said: string): Cannot => ({ at, said });
        const line = ts.isFunctionDeclaration(made) ? made : made.parent.parent;
        if (f.modifiers?.some(m => m.kind === ts.SyntaxKind.AsyncKeyword)) return say(own, `${name} can't wait here. Make it an async method.`);
        if (f.asteriskToken || f.typeParameters) return say(own, `${name} can't ${f.asteriskToken ? "use yield" : "have type parameters"} here. Make it a method.`);
        if (ts.isVariableDeclaration(made) && !(ts.isVariableStatement(line) && ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const)) return say(own, `${name} may be another function later. Use const ${name}.`);
        for (const p of f.parameters) {
            if (p.dotDotDotToken && !this.rests?.of(f)) return say(p, `${name} can't take ...${p.name.getText()}. Give it a list.`);
            if (!p.type && !p.initializer) return say(p, `Give ${p.name.getText()} a type, like ${p.name.getText()}: f32.`);
        }
        const inside = this.inside(f, name);
        if (inside) return inside;
        const family = this.family(f), reads = this.reads(f, family);
        for (const g of family) {
            const sets = this.sets(g, reads);
            if (sets && g !== f) return this.because(g, f, own);
            if (sets) {
                const { text } = sets.at, kept = this.keptAt(sets.at);
                return say(sets.at, sets.whole ? `${name} sets ${text}, a variable outside it. Return the new value: ${text} = ${name}(...).`
                    : `${name} changes ${text}, a variable outside it. ${kept ? `Change ${kept} itself.` : `Make ${text} a field.`}`);
            }
        }
        const cls = ts.findAncestor(member, ts.isClassLike) as ts.ClassLikeDeclaration | undefined, isStatic = !!cls && (!ts.isClassElement(member) || !!(ts.getCombinedModifierFlags(member) & ts.ModifierFlags.Static));
        if (cls?.heritageClauses?.some(h => h.types.some(t => this.isInput(this.checker.getTypeAtLocation(t))))) return say(own, `An input can't have functions like ${name}. Write its lines in sample.`);
        if (isStatic && !cls.name) return say(own, `${name} is in a class with no name. Name the class.`);
        const given: { name: string; type: string }[] = [], constants = new Map<ts.Symbol, string>();
        for (const [symbol, at] of reads) {
            const constant = literalOf(symbol);
            if (constant) constants.set(symbol, constant);
            else {
                const type = this.typeOf(symbol, at);
                if (!type) return say(at, `Give ${at.text} a type. ${name} reads it.`);
                given.push({ name: at.text, type });
            }
        }
        const uses = this.uses(own, member), wrong = this.wrongUse(uses, f, name, reads, constants, member);
        if (wrong) return wrong;
        for (const g of family) if (!this.busy.has(g) && !this.of(madeFor(g))) return this.because(g, f, own);
        const wholes = this.wholesOf(f), gives = f.type ? flat(f.type.getText()) + (this.methods?.isAsked(f, this) ? " | undefined" : this.isWhole(f) ? WHOLE : "") : this.gives(f, uses);
        if (gives === undefined) return say(own, `Give ${name} a return type, like (): f32 => ...`);
        const named = ts.isConstructorDeclaration(member) ? undefined : member.name ?? (member.parent as ts.VariableDeclaration | ts.PropertyAssignment | ts.PropertyDeclaration).name;
        const from = ts.isConstructorDeclaration(member) ? "new" : named && ts.isIdentifier(named) ? named.text : "in";
        let as = `${from}_${name}`;
        for (let i = 2; this.isTaken(as); i++) as = `${from}_${name}${i}`;
        return { f, own, name: as, on: !cls ? null : isStatic ? "class" : "this", given, constants, wholes, gives };
    }

    /** Why `f` can't be read so, where `g`, which it calls, can't: that is said where `g` is, unless nothing looks in there. */
    private because(g: Func, f: Func, own: ts.Identifier): Cannot {
        return (within(g, f) && !this.busy.has(g) && this.cannot(madeFor(g)!)) || { at: own, said: "" };
    }

    /** What in the body of `f` only the method itself can do. */
    private inside(f: Func, name: string): Cannot | null {
        let found: Cannot | null = null;
        const visit = (n: ts.Node, arrow: boolean): void => {
            if (found) return;
            if (n.kind === ts.SyntaxKind.ThisKeyword && !arrow) found = { at: n, said: `this isn't the object in ${name}. Write const ${name} = (...) => { ... }.` };
            if (n.kind === ts.SyntaxKind.SuperKeyword) found = { at: n, said: `${name} can't use super here. Make it a method.` };
            if (ts.isCallExpression(n) && ts.isIdentifier(n.expression) && n.expression.text === "View") found = { at: n, said: `A View can't be in ${name}. Make ${name} a method.` };
            const under = arrow && !ts.isFunctionExpression(n) && !ts.isFunctionDeclaration(n);
            ts.forEachChild(n, c => visit(c, under));
        };
        ts.forEachChild(f, c => visit(c, ts.isArrowFunction(f)));
        return found;
    }

    /** `f` and the functions of the same method that it calls, and those that they do. */
    private family(f: Func): readonly Func[] {
        const all: Func[] = [f];
        for (let i = 0; i < all.length; i++) {
            const visit = (n: ts.Node): void => {
                const other = ts.isIdentifier(n) ? functionOf(this.checker.getSymbolAtLocation(n)?.valueDeclaration) : null;
                if (other && !all.includes(other) && this.memberOf(other) === this.memberOf(f)) all.push(other);
                ts.forEachChild(n, visit);
            };
            visit(all[i]!);
        }
        return all;
    }

    /** The variables around `f` that it and its family read, in the order they're made, each with where it's read. */
    private reads(f: Func, family: readonly Func[]): ReadonlyMap<ts.Symbol, ts.Identifier> {
        const found = new Map<ts.Symbol, ts.Identifier>(), member = this.memberOf(f)!;
        for (const g of family) {
            const visit = (n: ts.Node): void => {
                if (ts.isTypeNode(n)) return;
                const symbol = ts.isIdentifier(n) ? this.symbolOf(n) : undefined, made = symbol?.valueDeclaration;
                if (symbol && made && (ts.isVariableDeclaration(made) || ts.isParameter(made) || ts.isBindingElement(made)) && !functionOf(made)
                    && within(made, member) && !within(made, g) && !within(made, f) && !found.has(symbol)) found.set(symbol, n as ts.Identifier);
                ts.forEachChild(n, visit);
            };
            visit(g);
        }
        return new Map([...found].sort(([a], [b]) => a.valueDeclaration!.pos - b.valueDeclaration!.pos));
    }

    /** The field that the variable `at` names an object or a list of: `this.stat` of `const { stat } = this;`. */
    private keptAt(at: ts.Identifier): string | null {
        const made = this.symbolOf(at)?.valueDeclaration;
        const of = made && ts.isVariableDeclaration(made) && made.initializer ? bare(made.initializer) : null;
        if (of) return ts.isPropertyAccessExpression(of) || ts.isElementAccessExpression(of) || of.kind === ts.SyntaxKind.ThisKeyword ? flat(of.getText()) : null;
        const from = made && ts.isBindingElement(made) && ts.isObjectBindingPattern(made.parent) && ts.isVariableDeclaration(made.parent.parent) ? made.parent.parent.initializer : undefined;
        return from && ts.isIdentifier((made as ts.BindingElement).propertyName ?? at) ? `${flat(from.getText())}.${((made as ts.BindingElement).propertyName ?? at).getText()}` : null;
    }

    /** One of `reads` that `f` gives another value (`whole`), or changes: a list, a Map, a Set or a plain object, which a method would have a copy of. */
    private sets(f: Func, reads: ReadonlyMap<ts.Symbol, ts.Identifier>): { readonly at: ts.Identifier; readonly whole: boolean } | null {
        let found: { at: ts.Identifier; whole: boolean } | null = null;
        const look = (place: ts.Expression, whole: boolean): void => {
            const e = bare(place);
            // (`me` of `const me = this;` is `this` in the method too)
            if (ts.isIdentifier(e) && reads.has(this.symbolOf(e)!)) found ??= whole || !literalOf(this.symbolOf(e)!) && this.isCopied(e) ? { at: e, whole } : null;
            else if (ts.isElementAccessExpression(e) || ts.isPropertyAccessExpression(e)) look(e.expression, false);
            else if (ts.isArrayLiteralExpression(e)) e.elements.forEach(x => look(x, whole));
            else if (ts.isObjectLiteralExpression(e)) e.properties.forEach(p => { if (ts.isPropertyAssignment(p)) look(p.initializer, whole); else if (ts.isShorthandPropertyAssignment(p)) look(p.name, whole); });
        };
        const visit = (n: ts.Node): void => {
            const place = writes(n);
            if (place) look(place, true);
            if (ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && LISTS.has(n.expression.name.text)) look(n.expression.expression, false);
            ts.forEachChild(n, visit);
        };
        visit(f);
        return found;
    }

    private isCopied(e: ts.Expression): boolean {
        let type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(e));
        if (type.isTypeParameter()) type = this.checker.getBaseConstraintOfType(type) ?? type; // `this`
        const made = type.getSymbol()?.declarations?.[0];
        if (this.checker.isArrayType(type) || /^(Readonly)?(Map|Set)$/.test(type.getSymbol()?.getName() ?? "")) return true;
        // (An entity is itself wherever it's named, and so is a component)
        const isEntity = (t: ts.Type): boolean => t.getSymbol()?.getName() === "Simulated" || !!t.getBaseTypes?.()?.some(isEntity);
        return !!made && !made.getSourceFile().isDeclarationFile && !isEntity(type);
    }

    /** (Which has nothing but its values and `sample`) */
    private isInput(type: ts.Type): boolean {
        const made = type.getSymbol();
        return made?.getName() === "Input" && !!made.declarations?.some(d => d.getSourceFile().isDeclarationFile) || !!type.getBaseTypes()?.some(t => this.isInput(t));
    }

    private uses(own: ts.Identifier, member: ts.Node): readonly ts.Identifier[] {
        const found: ts.Identifier[] = [], symbol = this.checker.getSymbolAtLocation(own);
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && n !== own && this.symbolOf(n) === symbol) found.push(n);
            ts.forEachChild(n, visit);
        };
        visit(member);
        return found;
    }

    /** A use of the function that isn't a call a method can be called by. */
    private wrongUse(uses: readonly ts.Identifier[], f: Func, name: string, reads: ReadonlyMap<ts.Symbol, ts.Identifier>, constants: ReadonlyMap<ts.Symbol, string>, member: Member): Cannot | null {
        for (const use of uses) {
            const list = this.listGiven(use, f), call = use.parent;
            if (!ts.isCallExpression(call) || !list && (call.expression !== use || call.questionDotToken)) {
                return { at: use, said: ts.isCallExpression(call) && call.arguments.includes(use) ? `${name} can't be given to another function. Write x => ${name}(x).` : `${name} can only be called here. Make it a method.` };
            }
            const spread = list ? undefined : call.arguments.slice(0, this.rests?.of(f) ? f.parameters.length - 1 : undefined).find(ts.isSpreadElement);
            if (spread) return { at: spread, said: `${name} can't take ${spread.getText()}. Give it a list.` };
            for (let at: ts.Node = call; at !== member; at = at.parent) {
                if (ts.isCallExpression(at) && ts.isIdentifier(at.expression) && at.expression.text === "View") return { at: use, said: `A View can't call ${name}. Make it a method.` };
            }
            const seen = this.checker.getSymbolsInScope(call, ts.SymbolFlags.Variable);
            for (const [symbol, { text }] of reads) {
                if (constants.has(symbol)) continue;
                // (A parameter of another of these may have the name at the call)
                if (!seen.includes(symbol)) return { at: use, said: `${name} reads ${text}, and another ${text} is here. Rename one.` };
                const sets = (n: ts.Node): boolean => {
                    const place = writes(n), to = place && bare(place);
                    return !!to && ts.isIdentifier(to) && this.symbolOf(to) === symbol || !!ts.forEachChild(n, sets);
                };
                if (call.arguments.some(sets)) return { at: use, said: `${name} reads ${text}, which this line sets first. Set it on a line before.` };
            }
        }
        return null;
    }

    /** The type of a variable that `f` is given, as TypeScript writes it. */
    private typeOf(symbol: ts.Symbol, at: ts.Identifier): string | null {
        const made = symbol.valueDeclaration!, said = ts.isVariableDeclaration(made) || ts.isParameter(made) ? made.type : undefined;
        const list = this.checker.isArrayType(this.checker.getTypeOfSymbolAtLocation(symbol, at));
        if (said) return `${flat(said.getText())}${ts.isParameter(made) && made.questionToken ? " | undefined" : ""}${this.isPlain(said) && this.whole.isVariable(symbol, list) ? WHOLE : ""}`;
        const none = this.none(this.checker.getTypeOfSymbolAtLocation(symbol, made)), whole = this.whole.isVariable(symbol, list) ? this.wholeText(this.whole.isI32Variable(symbol), list, none) : null;
        if (whole) return whole;
        const first = ts.isVariableDeclaration(made) && made.initializer ? bare(made.initializer) : null, copied = first && this.copied(first);
        return copied ? this.written(copied, at) : (first && this.said(first, at)) ?? this.written(this.checker.getTypeOfSymbolAtLocation(symbol, made), at);
    }

    /** The type of what `e` is a copy of: `{ ...slot }`, or a variable that has one. */
    private copied(e: ts.Expression): ts.Type | null {
        e = bare(e);
        const first = ts.isObjectLiteralExpression(e) ? e.properties[0] : undefined;
        if (first) return ts.isSpreadAssignment(first) ? this.checker.getTypeAtLocation(first.expression) : null;
        const made = ts.isIdentifier(e) ? this.checker.getSymbolAtLocation(e)?.valueDeclaration : undefined;
        return made && ts.isVariableDeclaration(made) && !made.type && made.initializer && made.end <= e.pos ? this.copied(made.initializer) : null;
    }

    /** The type that the code says of what `e` reads, where that has an i32 in it, which TypeScript has as a number: `Map<string, i32>`. */
    private said(e: ts.Expression, at: ts.Node): string | null {
        const text = this.saidOf(e);
        return text && this.saidIn(text, at);
    }

    /** ...as the code says it there. */
    saidOf(e: ts.Expression): string | null {
        e = bare(e);
        let text: string | null = null;
        if (ts.isNewExpression(e)) text = e.typeArguments ? `${e.expression.getText()}<${e.typeArguments.map(t => t.getText()).join(", ")}>` : null;
        else if (ts.isPropertyAccessExpression(e) || ts.isIdentifier(e)) {
            const made = this.checker.getSymbolAtLocation(ts.isIdentifier(e) ? e : e.name)?.valueDeclaration;
            if (!made || !(ts.isPropertyDeclaration(made) || ts.isPropertySignature(made) || ts.isVariableDeclaration(made) || ts.isParameter(made))) return null;
            text = made.type?.getText() ?? null;
            if (!text && !ts.isPropertySignature(made) && made.initializer) return this.saidOf(made.initializer);
        } else if (ts.isCallExpression(e)) {
            const runs = this.checker.getResolvedSignature(e)?.declaration;
            text = runs && !ts.isJSDocSignature(runs) ? runs.type?.getText() ?? null : null;
        }
        return text && /\bi32\b/.test(text) ? text : null;
    }

    /** The type `text`, which has an i32 in it, as it's said at `at`. */
    saidIn(text: string, at: ts.Node): string | null {
        if (!/\bi32\b/.test(text)) return null;
        const names = new Set(this.checker.getSymbolsInScope(at, ts.SymbolFlags.Type | ts.SymbolFlags.Alias).map(s => s.name));
        const known = (text.match(/[A-Za-z_$][\w$]*/g) ?? []).every(n => n === "i32" || names.has(n) || ["number", "string", "boolean", "null", "undefined"].includes(n));
        return known ? flat(text.replace(/\bi32\b/g, I32)) : null;
    }

    private isPlain(type: ts.TypeNode): boolean {
        return /^(number|f32)(\[\])?$/.test(type.getText());
    }

    written(type: ts.Type, at: ts.Node): string | null {
        if (this.checker.isTupleType(type)) { // const names = ["a", "b"] as const
            const all = this.checker.getTypeArguments(type as ts.TypeReference).map(t => this.checker.typeToString(this.checker.getBaseTypeOfLiteralType(t)));
            return all.length && all.every(t => t === all[0]) ? `${all[0]}[]` : null;
        }
        type = type.isLiteral() ? this.checker.getBaseTypeOfLiteralType(type) : type.isTypeParameter() ? this.checker.getBaseConstraintOfType(type) ?? type : type; // (const me = this;)
        const node = this.checker.typeToTypeNode(type, at, ts.NodeBuilderFlags.NoTruncation);
        const has = (n: ts.Node): boolean => ts.isTypeLiteralNode(n) || !!ts.forEachChild(n, has);
        if (!node || has(node)) return node && this.objects?.text(type, at) || null;
        return flat(ts.createPrinter({ removeComments: true }).printNode(ts.EmitHint.Unspecified, node, at.getSourceFile()));
    }

    /** What `type` may be instead of a value. */
    none(type: ts.Type): string {
        const has = (flag: ts.TypeFlags): boolean => type.isUnion() && type.types.some(t => t.flags & flag);
        return `${has(ts.TypeFlags.Null) ? " | null" : ""}${has(ts.TypeFlags.Undefined) ? " | undefined" : ""}`;
    }

    /** The type of a whole number, or of a list of them. Null for one that may be missing and is no i32, which only its value says. */
    wholeText(isI32: boolean, list: boolean, none: string): string | null {
        return isI32 ? `${I32}${list ? "[]" : ""}${none}` : none ? null : `number${list ? "[]" : ""}${WHOLE}`;
    }

    /** What `f` gives back: null for nothing, and undefined where its type can't be written. */
    private gives(f: Outer, uses: readonly ts.Expression[]): string | null | undefined {
        const type = this.givesOf(f, uses);
        return type && this.methods?.isAsked(f, this) && !/\bundefined\b/.test(type) ? `${type.replace(WHOLE, "")} | undefined` : type;
    }

    private givesOf(f: Outer, uses: readonly ts.Expression[]): string | null | undefined {
        const type = this.checker.getSignatureFromDeclaration(f)!.getReturnType();
        if (type.flags & (ts.TypeFlags.Void | ts.TypeFlags.Undefined | ts.TypeFlags.Never)) return null;
        // (`const add = (n: number) => this.total += n;`, whose value no line takes)
        const isNobodys = (u: ts.Expression): boolean => {
            const list = this.listGiven(u, f);
            return ts.isExpressionStatement(u.parent.parent) && (!list || (list.expression as ts.PropertyAccessExpression).name.text === "forEach");
        };
        if (!ts.isBlock(f.body!) && uses.every(isNobodys)) return null;
        const list = this.checker.isArrayType(this.checker.getNonNullableType(type)), whole = this.whole.isGiven(f, list) ? this.wholeText(returnsOf(f).some(e => this.whole.hasI32(e)), list, this.none(type)) : null;
        if (whole) return whole;
        const copies = returnsOf(f).map(e => this.copied(e));
        return this.written(copies[0] && copies.every(t => t === copies[0]) ? copies[0] : type, f) ?? undefined;
    }

    /**
     * Whether the code asks if `e`, or the variable that has it, is there. `isHanded` is told where it's given back, and with
     * that one a text that has it asks too, which says so, and what may have nothing itself. `seen`: the variables that have it.
     */
    isAskedIfNone(e: ts.Expression, member: ts.Node, isHanded?: () => void, seen: Set<ts.Symbol> = new Set()): boolean {
        let up: ts.Node = e.parent;
        for (; ts.isParenthesizedExpression(up); up = up.parent) e = up;
        if (ts.isBinaryExpression(up)) {
            const op = up.operatorToken.kind, other = up.left === e ? up.right : up.left;
            if (op === ts.SyntaxKind.QuestionQuestionToken || op === ts.SyntaxKind.QuestionQuestionEqualsToken) return up.left === e || !!isHanded && this.isAskedIfNone(up, member, isHanded, seen);
            if (isHanded && op === ts.SyntaxKind.EqualsToken && up.right === e) return this.isForNone(e) || ts.isIdentifier(up.left) && this.isVariableAsked(up.left, member, isHanded, seen);
            return other.kind === ts.SyntaxKind.NullKeyword || ts.isIdentifier(other) && other.text === "undefined";
        }
        if (ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) return up.expression === e && !!up.questionDotToken;
        if (ts.isTypeOfExpression(up) || isHanded && ts.isTemplateSpan(up)) return true;
        if (isHanded && (ts.isReturnStatement(up) || ts.isArrowFunction(up))) isHanded();
        if (isHanded && ts.isConditionalExpression(up) && up.condition !== e) return this.isAskedIfNone(up, member, isHanded, seen);
        if (isHanded && this.isForNone(e)) return true;
        // (0, "" and false are what the match has there, and as false as undefined is)
        const isTruth = ts.isPrefixUnaryExpression(up) && up.operator === ts.SyntaxKind.ExclamationToken || ts.isIfStatement(up) || ts.isConditionalExpression(up) && up.condition === e;
        if (isTruth) return !(this.checker.getTypeAtLocation(e).flags & (ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike));
        return ts.isVariableDeclaration(up) && ts.isIdentifier(up.name) && this.isVariableAsked(up.name, member, isHanded, seen);
    }

    private isVariableAsked(name: ts.Identifier, member: ts.Node, isHanded: (() => void) | undefined, seen: Set<ts.Symbol>): boolean {
        const symbol = this.checker.getSymbolAtLocation(name), made = symbol?.valueDeclaration;
        if (!symbol || seen.has(symbol) || !made || !ts.isVariableDeclaration(made)) return false;
        seen.add(symbol);
        return this.uses(name, member).some(u => this.isAskedIfNone(u, member, isHanded, seen));
    }

    /** Whether `e` is given to what may have nothing, a parameter that may be left out: the project's own, as the others take 0 for it. */
    private isForNone(e: ts.Expression): boolean {
        const { parent } = e, runs = ts.isCallExpression(parent) || ts.isNewExpression(parent) ? this.checker.getResolvedSignature(parent)?.declaration : undefined;
        if (ts.isCallExpression(parent) && (!runs || runs.getSourceFile().isDeclarationFile)) return false;
        const type = this.checker.getContextualType(e);
        return !!type && type.isUnion() && type.types.some(t => t.flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Null));
    }

    private givesWhole(f: Outer): boolean {
        return this.whole.isGiven(f);
    }

    /** The method, the constructor or the getter of a class that `node` is in, or the function outside the classes. */
    private memberOf(node: ts.Node): Member | null {
        const found = ts.findAncestor(node.parent, n => ts.isClassElement(n) || ts.isClassLike(n) || this.reached.has(n as Outer));
        return found && (ts.isMethodDeclaration(found) || ts.isConstructorDeclaration(found) || ts.isAccessor(found) || this.reached.has(found as Outer)) ? found as Member : null;
    }

    private symbolOf(n: ts.Identifier): ts.Symbol | undefined {
        return ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
    }
}

/**
 * The text of `f` on one line, each character where it was: what a line's end says there is said with a `;`, and what is
 * written beside the code is left out.
 */
export function onOneLine(f: ts.Node, file: ts.SourceFile): string {
    const start = f.getStart(file), out = file.text.slice(start, f.end).split("");
    const clear = (from: number, to: number): void => { for (let i = Math.max(from, start); i < to; i++) out[i - start] = " "; };
    const ends: number[] = [];
    const visit = (n: ts.Node): void => {
        if (ts.isJSDoc(n)) return clear(n.pos, n.end);
        const all = n.getChildren(file);
        if (!all.length) clear(n.getFullStart(), n.getStart(file));
        else all.forEach(visit);
        if ((ts.isExpressionStatement(n) || ts.isVariableStatement(n) || ts.isReturnStatement(n) || ts.isBreakOrContinueStatement(n) || ts.isDoStatement(n))
            && file.text[n.end - 1] !== ";" && n.end < f.end && file.text[n.end] !== "}") ends.push(n.end - start);
    };
    visit(f);
    for (const at of ends) out[at] = ";";
    return out.join("");
}

/** What makes `f`: its variable, or its own line. */
function madeFor(f: Func): ts.Node | undefined {
    return ts.isFunctionDeclaration(f) ? f : ts.findAncestor(f, ts.isVariableDeclaration);
}

/** `8` of `const w = 8;`, and `this` of `const me = this;`. */
function literalOf(symbol: ts.Symbol): string | null {
    const made = symbol.valueDeclaration!;
    if (!ts.isVariableDeclaration(made) || !made.initializer || !(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const) || !ts.isVariableStatement(made.parent.parent)) return null;
    const e = made.initializer, of = ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.MinusToken ? e.operand : e;
    if (ts.isNumericLiteral(of)) return of === e ? e.getText() : `(${e.getText()})`;
    return ts.isStringLiteral(e) || [ts.SyntaxKind.TrueKeyword, ts.SyntaxKind.FalseKeyword, ts.SyntaxKind.ThisKeyword].includes(e.kind) ? e.getText() : null;
}

function within(node: ts.Node, of: ts.Node): boolean {
    return node.pos >= of.pos && node.end <= of.end && node.getSourceFile() === of.getSourceFile();
}

function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    return e;
}

function flat(text: string): string {
    return text.replace(/\s*\r?\n\s*/g, " ");
}
