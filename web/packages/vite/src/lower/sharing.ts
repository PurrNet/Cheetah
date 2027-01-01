// What of a value is the same object as one another place has. TypeScript puts an object in two places by its reference
// (`this.low = this.cells.filter(c => c.hp < 5)`, `{ ...this.bag }`'s list, what a method returns of a list it was given),
// and the match a copy in each. Both are the same until one of them is changed: that is found here, and refused.

import ts from "@typescript/typescript6";
import { isWorked } from "./again.js";
import type { Classes } from "./classes.js";
import { takenBy } from "./cuts.js";
import { pairsOf } from "./filled.js";
import { runsAfter } from "./flow.js";
import { inside, onlyAsked, type Helpers } from "./helpers.js";
import type { Had } from "./having.js";
import type { PType, SimStruct } from "./model.js";
import { valueOf } from "./maybe.js";

/** Where an object is: in the field or the variable `name`, at `path` in it, each step a field's name or "[]" for an element. */
interface Place {
    readonly name: ts.Symbol;
    readonly path: readonly string[];
    /** What it is in, as the code writes it, from `name` inwards: giving one of these another whole takes the object out. */
    readonly texts: readonly string[];
    /** The object itself as the code writes it, where that says which one it is: `this.cells[0]`, not one a filter gave. */
    readonly exact?: string;
}

/** An object that a value has at `path` in it, and `from` has too. */
interface Shared {
    readonly path: readonly string[];
    readonly from: Place;
    /** Where the two came to share it. */
    readonly at: ts.Node;
    /** The filter that picked it. */
    readonly by?: ts.Expression;
    /** The variable it comes by, where one does. */
    readonly via?: ts.Symbol;
    /** ...a loop's own, which has another in the next turn. */
    readonly turn?: ts.Symbol | undefined;
    /** What declares each variable it comes by, from the first. */
    readonly made?: readonly ts.Node[];
    /** Where it's put, by the variable that has it: `slot` of `low.push(slot)`. */
    readonly spot?: ts.Node | undefined;
    /** Whether it was in a list of a variable's on the way, which says no more which one it is. */
    readonly loose?: boolean;
    /** Another place that the variable's own object was put in, by this: `this.units.push(unit)`, where `unit` goes on to a second. */
    readonly also?: ts.Expression;
    /** The part of the code to write as a copy: `[...items]`'s items, a filter's call, `{ ...bag }`. */
    readonly said: ts.Expression;
}

/** What was found of values and of variables. */
interface Answers {
    readonly of: Map<ts.Node, Shared[]>;
    readonly values: Map<ts.Symbol, readonly Shared[]>;
}

/** Where a method puts what is at `given` in its parameter: at `path` in `to`. */
interface Landing {
    readonly given: readonly string[];
    readonly path: readonly string[];
    readonly to: Place;
}

type Asked = Partial<Pick<Shared, "by" | "turn" | "via" | "spot" | "from" | "said">>;

/** What was asked of an object, as the code writes it: by a filter, or by an `if` in a loop. `not`: where the answer was no. */
interface Test {
    readonly of: ts.Expression;
    /** The object's name in it. */
    readonly name: string;
    readonly not: boolean;
}

/** A value put in a place, which shares an object with another. */
interface Put {
    readonly value: ts.Expression;
    readonly shared: Shared;
    /** Where the object is in what it was put in. */
    readonly to: Place;
    readonly whole: Place;
    /** Whether it's a variable's first value, which no `halvedBy` asks of. */
    readonly first: boolean;
}

/** The types whose values share nothing. */
const PLAIN = ts.TypeFlags.NumberLike | ts.TypeFlags.StringLike | ts.TypeFlags.BooleanLike | ts.TypeFlags.Null | ts.TypeFlags.Undefined | ts.TypeFlags.Void;

/** A line that puts something in a place, and the variables that it puts there whole or in something new, by their names: `{ at: unit }`. */
interface Putting {
    readonly n: ts.Node;
    /** Whether one of its values may be an object, or have one: a number shares nothing. */
    readonly kept: boolean;
    readonly whole: ReadonlyMap<string, readonly { readonly of: ts.Identifier; readonly value: ts.Expression; readonly path: readonly string[] }[]>;
}

/** What is refused: where, and why. */
export interface Halved {
    readonly at: ts.Node;
    readonly said: string;
}

const METHODS_KEEPING = new Set(["filter", "slice", "values", "sort", "toSorted", "reverse", "toReversed"]);
/** A struct of more fields than these is long to write out. */
const FEW = 4;
/** How often a variable's values are asked again for what they share: `at = at.next` finds another place each time. */
const TURNS = 4;
/** A container's methods that read nothing in its elements. */
const METHODS_BLIND = new Set(["push", "clear", "add", "set", "delete", "has"]);
const same = (a: readonly string[], b: readonly string[]) => a.length === b.length && begins(a, b);
/** Whether `a` begins with `b`. */
const begins = (a: readonly string[], b: readonly string[]) => b.every((step, i) => a[i] === step);

export class Sharing {
    /** What is being asked about, and how many were before it. */
    private busy = new Map<ts.Node, number>();
    private depth = 0;
    /** The first of `busy`, and of `found`, that what is being asked came back to: its answer is no whole one without. */
    private leans = Infinity;
    private asks = Infinity;
    /** What the values of each variable being asked about share, as far as it's known, and how many were before it (`values`). */
    private readonly found = new Map<ts.Symbol, { readonly shared: readonly Shared[]; readonly depth: number }>();
    /** Whole answers: what each value, and what each variable's values, share. */
    private readonly known: Answers = { of: new Map(), values: new Map() };
    /** ...and those by what `found` has now. */
    private now: Answers = { of: new Map(), values: new Map() };
    private readonly numbers = new Map<ts.Symbol, number>();
    private readonly landed = new Map<ts.Node, Map<number, readonly Landing[]>>();
    /** Every value the game puts somewhere, by the field or the variable that has an object of it. */
    private puts: Map<ts.Symbol, Put[]> | undefined;

    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes, private readonly helpers: Helpers, private readonly sources: readonly ts.SourceFile[]) {}

    // ---- What a value shares ----

    /** The objects in what `node` gives that a place has too, itself among them (`path` []) where it is no new one. */
    private shared(node: ts.Expression): Shared[] {
        const e = bare(node), known = this.known.of.get(e) ?? this.now.of.get(e), open = this.busy.get(e);
        if (known) return known;
        if (open !== undefined) { // A list made of itself, a method that calls itself
            this.leans = Math.min(this.leans, open);
            return [];
        }
        const depth = ++this.depth, { leans, asks } = this;
        this.leans = this.asks = Infinity;
        this.busy.set(e, depth);
        try {
            const read = this.read(e);
            if (this.leans >= depth) {
                (this.asks === Infinity ? this.known : this.now).of.set(e, read);
                this.leans = Infinity;
            }
            return read;
        } finally {
            this.busy.delete(e);
            this.depth--;
            this.leans = Math.min(this.leans, leans);
            this.asks = Math.min(this.asks, asks);
        }
    }

    private read(e: ts.Expression): Shared[] {
        if (ts.isConditionalExpression(e)) return [...this.shared(e.whenTrue), ...this.shared(e.whenFalse)];
        if (ts.isBinaryExpression(e)) return [...this.shared(e.left), ...this.shared(e.right)];
        if (ts.isArrayLiteralExpression(e)) {
            return e.elements.flatMap(x => ts.isSpreadElement(x) ? this.kept(x.expression, bare(x.expression)) : under("[]", this.shared(x)));
        }
        if (ts.isSpreadElement(e)) return this.kept(e.expression, bare(e.expression));
        if (ts.isObjectLiteralExpression(e)) {
            return e.properties.flatMap(p => ts.isSpreadAssignment(p) ? this.parts(p.expression, e).filter(s => !isReplaced(p, s.path[0]!))
                : ts.isPropertyAssignment(p) && !ts.isComputedPropertyName(p.name) ? under(p.name.text, this.shared(p.initializer))
                : ts.isShorthandPropertyAssignment(p) ? under(p.name.text, this.shared(p.name)) : []);
        }
        if (ts.isNewExpression(e)) {
            const [of] = e.arguments ?? [], pairs = pairsOf(e);
            if (pairs) return pairs.flatMap(([, value]) => under("[]", this.shared(value)));
            return of && ts.isIdentifier(e.expression) && ["Map", "Set"].includes(e.expression.text) ? this.kept(of, e) : [];
        }
        if (ts.isIdentifier(e)) return this.variable(e);
        // A number or a string is no object: `this.slots.map(s => s.name)` shares nothing with the slots
        if ((ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e)) && !this.classes.isKept(this.typeOf(e))) return [];
        if (ts.isPropertyAccessExpression(e)) {
            const field = this.checker.getSymbolAtLocation(e.name);
            if (!field) return [];
            if (!this.classes.isKept(this.typeOf(e))) return []; // A number, a text, an enum's value: a copy in TypeScript too
            if (field.flags & ts.SymbolFlags.Accessor) return this.returned(e);
            if (this.within(e.expression)) return inner(this.shared(e.expression), e.name.text, undefined, e);
            const text = written(e);
            return [{ path: [], from: { name: field, path: [], texts: [text], exact: text }, at: e, said: e }];
        }
        if (ts.isElementAccessExpression(e)) return inner(this.shared(e.expression), "[]", written(e), e);
        if (!ts.isCallExpression(e)) return [];
        if (ts.isPropertyAccessExpression(e.expression)) {
            const on = e.expression.expression, name = e.expression.name.text, f = e.arguments[0];
            const type = this.typeOf(on), kind = this.checker.isArrayType(type) ? "list" : type.getSymbol()?.getName();
            if (kind === "list" || kind === "Map" || kind === "ReadonlyMap") {
                if (METHODS_KEEPING.has(name)) {
                    const kept = this.kept(on, e);
                    return name === "filter" && f ? kept.map(s => s.at === e ? { ...s, by: f } : s) : kept;
                }
                if (name === "get" || name === "find") return inner(this.shared(on), "[]", written(e), e);
                // Out of this list, and still in the one that this is a copy of: `const all = [...this.bag]; const first = all.shift()!;`
                if (name === "pop" || name === "shift") return inner(this.shared(on).filter(s => s.path.length), "[]", undefined, e);
                if (name === "splice") return this.shared(on).filter(s => s.path.length);
                if (name === "reduce") return inner(this.shared(on), "[]", undefined, e);
                if (name === "map" && f && ts.isArrowFunction(bare(f))) return under("[]", returnsOf(bare(f)).flatMap(r => this.shared(r)));
                return [];
            }
        }
        return this.returned(e);
    }

    /** Whether `on.field` is a part of the variable or the value that `on` is: what a field of the match's is not. */
    private within(on: ts.Expression): boolean {
        const e = bare(on);
        if (e.kind === ts.SyntaxKind.ThisKeyword || e.kind === ts.SyntaxKind.SuperKeyword || this.classes.isReference(e)) return false;
        const struct = this.classes.structAt(e);
        if (struct) return !struct.plain;
        const kind = this.classes.classOf(this.typeOf(e).getSymbol())?.kind;
        return kind === "event" || kind === "input";
    }

    private variable(e: ts.Identifier): Shared[] {
        const name = ts.isShorthandPropertyAssignment(e.parent) ? this.checker.getShorthandAssignmentValueSymbol(e.parent) : this.checker.getSymbolAtLocation(e);
        const made = name?.valueDeclaration;
        if (!name || !made || !this.classes.isKept(this.typeOf(e)) && !this.classes.structAt(e)) return [];
        const own: Shared = { path: [], from: { name, path: [], texts: [e.text], exact: e.text }, at: e, said: e };
        if (ts.isParameter(made)) {
            // A list's function's item: `cells.map(c => ({ ...c }))`
            const f = made.parent, call = ts.isArrowFunction(f) && ts.isCallExpression(f.parent) ? f.parent : null;
            if (!call || !ts.isPropertyAccessExpression(call.expression)) return [own, ...this.putBefore(name, e)];
            return f.parameters.indexOf(made) === (call.expression.name.text === "reduce" ? 1 : 0) ? inner(this.shared(call.expression.expression), "[]").map(s => ofTurn(s, name, e)) : [];
        }
        let at: ts.Node = made;
        while (ts.isBindingElement(at) || ts.isArrayBindingPattern(at)) at = at.parent; // for (const [id, cell] of this.byId)
        if (!ts.isVariableDeclaration(at)) return [own];
        const loop = at.parent.parent;
        // One that only names what a place has is no place of its own, until the place gives the object up
        const lone = (s: Shared) => {
            const by = this.givenUp(s.from, s, s.from), root = rootOf(name);
            return !!by && inside(by, root) && !!runsAfter(by, root, this.helpers.having.uses(name, root));
        };
        const all = (given: readonly Shared[]) => {
            const named = given.filter(s => !s.path.length);
            return [...named.length ? [] : [own], ...given, ...named.some(lone) ? [own] : [], ...this.putBefore(name, e)];
        };
        if (ts.isForOfStatement(loop)) return all(inner(this.shared(loop.expression), "[]", undefined, e).map(s => ofTurn(s, name, e)).filter(s => s.path.length || !this.helpers.naming.takenBefore(at, e))
            .map(s => !s.path.length && this.helpers.naming.there(at, e) ? { ...s, at: e } : s));
        const given = [...this.values(name, at), ...this.putInto(name, e)];
        // const copy = { ...this.bag }; copy.items = [...copy.items];
        // `slot.count += 1; low.push(slot);`: two have it from the push on. (What a `find` looks for may find another by then)
        const still = this.helpers.naming.still(at, e), there = still || this.helpers.naming.there(at, e);
        const now = (s: Shared) => still ? { at: e } : there ? { at: e, from: { name: s.from.name, path: s.from.path, texts: s.from.texts.filter(t => t !== s.from.exact) } } : {};
        return all(given.map(s => ({ ...s, via: name, ...(s.path.length ? {} : { made: [...s.made ?? [], at], spot: e, ...now(s) }) })).filter(s => {
            if (!s.path.length) return !this.helpers.naming.takenBefore(at, e, true);
            const part = s.path.reduce((p, name) => step(p, name), own.from), taken = this.takenOut(part, s, part) ?? this.takenOut(s.from, { ...s, via: name }, part);
            return !taken || taken.end > e.pos;
        }));
    }

    /**
     * What each value the variable is given shares. One may be of the variable's own, `out = add(out, 1)`: it's asked with what the
     * values were found to share so far, until they share nothing new. (Asking each inside another takes as many turns as they have orders)
     */
    private values(name: ts.Symbol, at: ts.VariableDeclaration): readonly Shared[] {
        const had = this.known.values.get(name) ?? this.now.values.get(name), open = this.found.get(name);
        if (had) return had;
        if (open) {
            this.asks = Math.min(this.asks, open.depth);
            return open.shared;
        }
        const given: ts.Expression[] = at.initializer ? [at.initializer] : [];
        const visit = (n: ts.Node): void => {
            if (ts.isBinaryExpression(n) && n.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isIdentifier(n.left)
                && this.checker.getSymbolAtLocation(n.left) === name) given.push(n.right);
            ts.forEachChild(n, visit);
        };
        if (at.parent.flags & ts.NodeFlags.Let) visit(blockOf(at));
        const { busy, now, leans, asks } = this, depth = ++this.depth;
        this.busy = new Map(); // The answer is kept, so it's asked as if nothing else were
        this.asks = Infinity;
        let shared: Shared[] = [];
        try {
            for (let turn = 0; turn < TURNS; turn++) {
                this.found.set(name, { shared, depth });
                this.now = { of: new Map(), values: new Map() };
                const all = new Map<string, Shared>();
                for (const s of given.flatMap(value => this.shared(value))) {
                    if (s.from.name === name && same(s.from.path, s.path)) continue; // Back where it was: the variable no longer has the list it was in
                    const key = [s.path.join("."), this.numberOf(s.from.name), s.from.path.join("."), s.from.exact ?? "", s.at.pos, s.said.pos, s.by?.pos ?? "", s.also?.pos ?? "", s.loose ?? ""].join("|");
                    if (!all.has(key)) all.set(key, s);
                }
                const more = all.size > shared.length;
                shared = [...all.values()];
                if (!more || this.asks > depth) break; // None of them is of its own
            }
        } finally {
            this.found.delete(name);
            Object.assign(this, { busy, now, leans });
            this.depth--;
            if (this.asks >= depth) this.asks = Infinity;
        }
        (this.asks === Infinity ? this.known : now).values.set(name, shared);
        this.asks = Math.min(this.asks, asks);
        return shared;
    }

    /** A number of its own for each name. */
    private numberOf(name: ts.Symbol): number {
        let number = this.numbers.get(name);
        if (number === undefined) this.numbers.set(name, number = this.numbers.size);
        return number;
    }

    /**
     * Whether the objects in the list that the variable `made` starts with are its alone from there on, as what had them gives them up:
     * `const dead = this.bag.filter(s => s.count < 1); this.bag = this.bag.filter(s => s.count >= 1);`. Where only another variable
     * that may still have one keeps it from that, how that's said.
     */
    ownsThose(made: ts.VariableDeclaration): boolean | string {
        const name = ts.isIdentifier(made.name) ? this.checker.getSymbolAtLocation(made.name) : undefined;
        if (!name || !made.initializer) return false;
        const own: Place = { name, path: [], texts: [name.name], exact: name.name }, given = this.shared(made.initializer).filter(s => s.path.length);
        let had: string | undefined;
        for (const s of given) {
            const from = { ...s, via: name }, part = s.path.reduce((p, name) => step(p, name), own), out = this.givenUp(s.from, from, part);
            if (!out) return false;
            had ??= this.whoHad(s.from, name.name, out, name);
        }
        return had ?? given.length > 0;
    }

    /** Where the variable's own object was put before `e` names it: `this.units.push(unit)`, and then `this.byId.set(unit.id, unit)`. */
    private putBefore(name: ts.Symbol, e: ts.Identifier): Shared[] {
        const root = rootOf(name), found: Shared[] = [];
        if (!this.classes.isKept(this.typeOf(e))) return found;
        const is = (n: ts.Identifier) => (ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n)) === name;
        for (const { n, whole } of this.putsIn(root)) {
            const paths = (whole.get(e.text) ?? []).filter(w => is(w.of));
            if (!paths.length || !runsAfter(n, root, [e]) || this.apart({ turn: name, spot: n }, { turn: name, spot: e }, between(n, e, root))) continue;
            for (const { value, path } of paths) for (const p of this.put(n)) {
                if (p.value === value) found.push(...p.to.filter(to => to.name !== name).map(to => ({ path: [], from: path.reduce((p, name) => step(p, name), to), at: e, said: e, also: value })));
            }
        }
        return found;
    }

    /** Whether `n` may put an object somewhere, or what has one, as `{ ...c }` has: a number shares nothing, so nobody asks where it goes. */
    private putsAny(n: ts.Node): boolean {
        const isPlain = (type: ts.Type): boolean => type.isUnion() ? type.types.every(isPlain) : (type.flags & PLAIN) !== 0;
        return ts.isPropertyDeclaration(n) || values(n).some(value => ts.isSpreadElement(value) || !isPlain(this.checker.getTypeAtLocation(value)));
    }

    private readonly putting = new Map<ts.Node, readonly Putting[]>();

    /** The lines of `root` that put something, in their order: looked for once, as each name in it asks for those of its own. */
    private putsIn(root: ts.Node): readonly Putting[] {
        const had = this.putting.get(root);
        if (had) return had;
        const all: Putting[] = [], visit = (n: ts.Node): void => {
            const given = values(n), whole = new Map<string, { of: ts.Identifier; value: ts.Expression; path: readonly string[] }[]>();
            for (const value of given) {
                const names: ts.Identifier[] = [], paths = carried(value, name => !!names.push(name));
                names.forEach((of, i) => (whole.get(of.text) ?? whole.set(of.text, []).get(of.text)!).push({ of, value, path: paths[i]! }));
            }
            if (given.length) all.push({ n, whole, kept: this.putsAny(n) });
            ts.forEachChild(n, visit);
        };
        visit(root);
        this.putting.set(root, all);
        return all;
    }

    /** What the variable's own list or struct was given before `e` names it: `low.push(this.cells[0]!)`. */
    private putInto(name: ts.Symbol, e: ts.Identifier): Shared[] {
        const root = rootOf(name), found: Shared[] = [];
        for (const { n, kept } of this.putsIn(root)) {
            if (!kept) continue;
            const into = this.pathFrom(name, ts.isCallExpression(n) ? (n.expression as ts.PropertyAccessExpression).expression : (n as ts.BinaryExpression).left);
            const path = into && (ts.isCallExpression(n) ? [...into, "[]"] : into);
            if (path?.length && runsAfter(n, root, [e])) {
                for (const value of values(n)) found.push(...path.reduceRight<Shared[]>((list, name) => under(name, list), this.shared(value).map(s => ({ ...s, spot: s.spot ?? value }))));
            }
        }
        return found;
    }

    /** The steps from the variable `name` to what `e` is, or null where `e` isn't in it. */
    private pathFrom(name: ts.Symbol, e: ts.Expression): string[] | null {
        const steps: string[] = [];
        for (let at = bare(e); ;) {
            if (ts.isIdentifier(at)) return at.text === name.name && this.checker.getSymbolAtLocation(at) === name ? steps : null;
            if (ts.isPropertyAccessExpression(at)) steps.unshift(at.name.text);
            else if (ts.isElementAccessExpression(at)) steps.unshift("[]");
            else return null;
            at = bare(at.expression);
        }
    }

    /** The elements a new list or Map has of `of`'s, `said` what makes it. */
    private kept(of: ts.Expression, said: ts.Expression): Shared[] {
        const type = this.typeOf(of);
        const held = this.checker.isArrayType(type) ? this.checker.getTypeArguments(type as ts.TypeReference)[0]
            : type.getSymbol()?.getName().endsWith("Map") ? this.checker.getTypeArguments(type as ts.TypeReference)[1] : undefined;
        if (!held || !this.classes.isKept(held)) return [];
        return this.shared(of).flatMap((s): Shared[] => s.path.length === 0 ? [{ ...s, path: ["[]"], from: step(s.from, "[]"), said, at: said }]
            : s.path[0] === "[]" ? [{ ...s, said }] : []);
    }

    /** The lists and structs in `of` that `{ ...of }`, `said`, has too: its other fields are its own. */
    private parts(of: ts.Expression, said: ts.Expression): Shared[] {
        const struct = this.classes.structAt(of);
        if (!struct || struct.plain) return [];
        const parts = struct.fields.filter(f => isKept(f.type)).map(f => f.name);
        return !parts.length ? [] : this.shared(of).flatMap((s): Shared[] => s.path.length === 0 ? parts.map(p => ({ ...s, path: [p], from: step(s.from, p), said, at: said }))
            : parts.includes(s.path[0]!) ? [{ ...s, said }] : []);
    }

    /** What the game's own method gives, as its caller has it. */
    private returned(call: ts.CallExpression | ts.PropertyAccessExpression): Shared[] {
        return this.helpers.callees(call).flatMap(method => returnsOf(method).flatMap(r => this.shared(r)).flatMap((s): Shared[] => {
            const made = s.from.name.valueDeclaration;
            if (!made || made.pos < method.pos || made.end > method.end || made.getSourceFile() !== method.getSourceFile()) {
                return [{ ...s, from: this.calledOn(s.from, call), at: call, said: ts.isObjectLiteralExpression(s.said) ? s.said : call }];
            }
            const at = ts.isParameter(made) ? (method as ts.MethodDeclaration).parameters.indexOf(made) : -1, given = ts.isCallExpression(call) ? call.arguments[at] : undefined;
            return !given ? [] : this.shared(given).flatMap(a => {
                const both = meet(a, s.from.path, s.path);
                return both ? [{ ...both, at: call, said: call }] : [];
            });
        }));
    }

    /** A place a method names by `this`, as its caller names it. */
    private calledOn(place: Place, call: ts.CallExpression | ts.NewExpression | ts.PropertyAccessExpression): Place {
        if (ts.isCallExpression(call) && call.expression.kind === ts.SyntaxKind.SuperKeyword) return place;
        const by = ts.isPropertyAccessExpression(call) ? call : ts.isCallExpression(call) ? call.expression : null, on = by && ts.isPropertyAccessExpression(by) ? bare(by.expression) : null;
        if (on && (on.kind === ts.SyntaxKind.ThisKeyword || on.kind === ts.SyntaxKind.SuperKeyword)) return place;
        if (!on) return { name: place.name, path: place.path, texts: place.texts.map(text => text.replace(/^this\b/, () => call.expression.getText())) }; // A new object's
        const as = (text: string) => text.replace(/^this\b/, () => written(on));
        return { ...place, texts: place.texts.map(as), ...(place.exact === undefined ? {} : { exact: as(place.exact) }) };
    }

    // ---- Where a value is put ----

    /** Each value `n` puts in a place, and the places that is: `this.low = cells`, `this.low.push(cell)`, `this.byId.set(3, cell)`. */
    private put(n: ts.Node): { readonly value: ts.Expression; readonly to: readonly Place[] }[] {
        if (ts.isBinaryExpression(n)) {
            if (n.operatorToken.kind !== ts.SyntaxKind.EqualsToken) return [];
            // (`last = slot;` has `last` name another, and leaves the one it named)
            const left = bare(n.left), name = ts.isIdentifier(left) ? this.checker.getSymbolAtLocation(left) : undefined;
            return [{ value: n.right, to: name && ts.isIdentifier(left) ? [{ name, path: [], texts: [left.text], exact: left.text }] : this.places(n.left) }];
        }
        // A field that a constructor starts: `path: Vec3[] = Route.points;`
        if (ts.isPropertyDeclaration(n) && n.initializer && ts.isIdentifier(n.name) && isWorked(this.classes.byNode.get(n.parent as ts.ClassDeclaration), n)) {
            const name = this.checker.getSymbolAtLocation(n.name)!, text = `this.${n.name.text}`;
            return [{ value: n.initializer, to: [{ name, path: [], texts: [text], exact: text }] }];
        }
        if (!ts.isCallExpression(n) || !ts.isPropertyAccessExpression(n.expression)) return [];
        const { expression: on, name: { text: name } } = n.expression;
        const value = name === "push" ? n.arguments[0] : name === "splice" ? n.arguments[2] : name === "set" ? n.arguments[1] : undefined;
        if (!value) return [];
        const to = this.places(on).map(p => step(p, "[]", name === "set" ? `${written(on)}.get(${written(n.arguments[0]!)})` : undefined));
        // push(...this.bag) puts what is in the bag beside what is there
        const beside = this.places(on).map(({ exact: _, ...place }) => place);
        return (name === "push" ? [...n.arguments] : [value]).map(value => ({ value, to: ts.isSpreadElement(value) ? beside : to }));
    }

    private places(e: ts.Expression): Place[] {
        const at = bare(e), whole = (e: ts.Expression) => this.shared(e).flatMap(s => s.path.length ? [] : [s.from]);
        // (`low[0]`, of a list with another's objects, is a place of low's own)
        if (ts.isElementAccessExpression(at)) return whole(at.expression).map(p => step(p, "[]", written(at)));
        if (ts.isPropertyAccessExpression(at) && this.within(at.expression)) return whole(at.expression).map(p => step(p, at.name.text));
        return whole(at);
    }

    /** Where `method`, and those it hands it on to, puts its parameter `at` or what is in it. */
    private landings(method: ts.Node, at: number): readonly Landing[] {
        let known = this.landed.get(method);
        if (!known) this.landed.set(method, known = new Map());
        const before = known.get(at);
        if (before) return before;
        known.set(at, []); // One that hands it to itself puts it nowhere else
        const { parameters, body } = method as ts.MethodDeclaration, p = parameters[at];
        if (!p || !body || !ts.isIdentifier(p.name)) return [];
        const symbols = ts.getModifiers(p)?.length ? this.checker.getSymbolsOfParameterPropertyDeclaration(p, p.name.text) : [this.checker.getSymbolAtLocation(p.name)!];
        const found: Landing[] = [], field = symbols.find(s => s.flags & ts.SymbolFlags.Property);
        // constructor(private cells: Cell[]) { }
        if (field) found.push({ given: [], path: [], to: { name: field, path: [], texts: [`this.${p.name.text}`], exact: `this.${p.name.text}` } });
        const own = (value: ts.Expression) => this.shared(value).filter(s => symbols.includes(s.from.name));
        const visit = (n: ts.Node): void => {
            if (this.putsAny(n)) for (const { value, to } of this.put(n)) {
                const kept = to.filter(p => !isLocal(p));
                if (kept.length) for (const s of own(value)) found.push(...kept.map(to => ({ given: s.from.path, path: s.path, to })));
            }
            if (ts.isCallExpression(n) || ts.isNewExpression(n)) {
                for (const on of this.helpers.callees(n)) n.arguments?.forEach((a, i) => {
                    const given = own(a);
                    if (given.length) for (const l of this.landings(on, i)) for (const s of given) {
                        const both = meet(s, l.given, l.path);
                        if (both) found.push({ given: both.from.path, path: both.path, to: this.calledOn(l.to, n) });
                    }
                });
            }
            ts.forEachChild(n, visit);
        };
        visit(body);
        known.set(at, found);
        return found;
    }

    // ---- What is refused ----

    /** Why the match can't put `value` where `n` (an assignment, a `push`, a `set`) does. Null where it can. */
    halvedBy(n: ts.Node, value: ts.Expression): Halved | null {
        return this.halved(value, this.put(n).flatMap(p => p.value === value ? p.to : []), this.shared(value));
    }

    /** ...have the variable `name` start as `value`: a struct, or a list's own items. (What it has of other lists is Lowerer.unchangedFrom's.) */
    halvedIn(name: ts.Identifier, value: ts.Expression): Halved | null {
        const symbol = this.checker.getSymbolAtLocation(name), e = bare(value);
        const all = !this.checker.isArrayType(this.typeOf(value)) ? this.shared(value)
            : ts.isArrayLiteralExpression(e) ? e.elements.flatMap(x => ts.isSpreadElement(x) ? [] : under("[]", this.shared(x))) : [];
        return symbol ? this.halved(value, [{ name: symbol, path: [], texts: [name.text], exact: name.text }], all) : null;
    }

    /** ...give `value` as the parameter `at` of what `call` may run, `methods`, which puts it somewhere. */
    halvedGiven(call: ts.Node, value: ts.Expression, methods: readonly ts.Node[], at: number): Halved | null {
        for (const l of methods.flatMap(m => this.landings(m, at))) {
            const given = this.shared(value).flatMap(s => {
                const both = meet(s, l.given, l.path);
                return both ? [{ ...both, at: value, said: ts.isObjectLiteralExpression(s.said) || s.said.pos >= value.pos && s.said.end <= value.end ? s.said : value }] : [];
            });
            const to = ts.isCallExpression(call) || ts.isNewExpression(call) ? this.calledOn(l.to, call) : l.to;
            const found = this.halved(value, [to], given);
            if (found) return found;
        }
        return null;
    }

    private halved(value: ts.Expression, places: readonly Place[], all: readonly Shared[]): Halved | null {
        const puts = all.flatMap(s => places.map(place => ({ s, place, to: s.path.reduce((p, name) => step(p, name), place) })));
        for (const { s, place, to } of puts) {
            const by = this.changed(s, to, place, value);
            if (by) return { at: value, said: this.whyHad(s, to, by) ?? this.why(s, to, by, value) };
        }
        for (const { s, place, to } of puts) {
            const too = this.changedToo(s, to, place, value);
            if (too) return { at: value, said: this.whyToo(too.shared, too.to, too.by) ?? this.why(too.shared, too.to, too.by, value) };
        }
        for (const { s, place, to } of puts) {
            if (place.exact === undefined || !s.from.texts.includes(place.exact) || !puts.some(p => this.keyOf(p.to) === this.keyOf(to) && this.keyOf(p.s.from) === this.keyOf(s.from) && this.twice(p.s, s, value))) continue;
            const { exact: _, ...any } = place, put = s.spot && ts.isExpression(s.spot) ? s.spot : s.said, by = this.changed({ ...s, at: value }, to, any, value);
            if (by) return { at: value, said: this.whyToo({ ...s, said: put }, to, by) ?? this.why(s, to, by, value) };
        }
        return null;
    }

    /** Whether `value`, a list that takes the place of the one its objects are from, may have one of them by both `a` and `b`: `keep.push(slot); keep.push(slot); this.bag = keep;`. */
    private twice(a: Shared, b: Shared, value: ts.Expression): boolean {
        const [at, there] = [a, b].map(s => s.spot && !inside(s.spot, value) ? s.spot : s.said) as [ts.Node, ts.Node];
        if (at === there && inside(at, value)) return false;
        let out: ts.Node = value;
        while (!linesTo(out, [at, there])) if (ts.isFunctionLike(out = out.parent)) return true;
        return this.mayBeOne(a, at, { shared: b, first: true }, there, out.parent, linesTo(out, [at, there])!);
    }

    // ---- What is put in two places before the first gives it up ----

    /** ...that `to`, or a place it goes on to from there, and another have: `this.low.push(this.bag[0]!); this.high.push(this.bag[0]!); this.bag = [];`. */
    private changedToo(s: Shared, to: Place, whole: Place, value: ts.Expression): { readonly shared: Shared; readonly to: Place; readonly by: ts.Node } | null {
        const home = whole.exact !== undefined && s.from.texts.includes(whole.exact); // this.cells = this.cells.filter(...)
        const out = this.givenUp(s.from, s, to), others: Shared[] = [...s.also || !out && !home ? [s] : [], ...home ? [] : this.putToo(s, value, out)];
        const here = (p: Place) => !isLocal(p) || inside(value, rootOf(p.name));
        const last = (a: ts.Node, b: ts.Node) => a.getSourceFile() === b.getSourceFile() && a.pos > b.pos ? a : b;
        // (What goes back to where it's from, and on from there, is that one's to answer for)
        for (const o of others) for (const [from, since] of o.also ? this.reach(o.from, o.also, value) : [[o.from, value] as const]) {
            for (const [at, then] of this.reach(to, value, value, o.also ? [] : [o.from])) {
                if (from === s.from && at === to || !here(from) || !here(at)) continue;
                const { exact: _, ...any } = whole, shared: Shared = { ...o, from, at: last(since, then) }, by = this.changed(shared, at, at === to && o.also !== value ? whole : any, value);
                if (by) return { shared, to: at, by };
            }
        }
        return null;
    }

    /** The other places that the object of `s` was put in, or is, till `out` takes it from where it's from. */
    private putToo(s: Shared, value: ts.Expression, out: ts.Node | null): Shared[] {
        const { from } = s;
        if (!out && !isLocal(from)) return [];
        return this.putsOf(from.name).flatMap((p): Shared[] => {
            const at = goesOn(from, p);
            if (!at || p.whole.exact !== undefined && p.shared.from.texts.includes(p.whole.exact) || !this.mayMeet(s, spotOf(s, value), out, p)) return [];
            return [{ path: s.path, from: at, at: value, said: s.said, also: p.value }];
        });
    }

    private putsOf(name: ts.Symbol): readonly Put[] {
        if (this.puts) return this.puts.get(name) ?? [];
        const puts = this.puts = new Map<ts.Symbol, Put[]>();
        const add = (value: ts.Expression, shared: Shared, whole: Place, first = false) => {
            if (isLocal(whole) && !whole.path.length && !shared.path.length) return; // const slot = this.bag[0]!, which only names it
            const put = { value, shared, whole, first, to: shared.path.reduce((p, name) => step(p, name), whole) }, those = puts.get(shared.from.name);
            if (those) those.push(put);
            else puts.set(shared.from.name, [put]);
        };
        const visit = (n: ts.Node): void => {
            if (this.putsAny(n)) for (const { value, to } of this.put(n)) if (this.classes.isKept(this.typeOf(value))) for (const s of this.shared(value)) for (const place of to) add(value, s, place);
            if (ts.isVariableDeclaration(n) && n.initializer && ts.isIdentifier(n.name) && this.classes.isKept(this.typeOf(n.initializer))) {
                const name = this.checker.getSymbolAtLocation(n.name)!;
                for (const s of this.shared(n.initializer)) add(n.initializer, s, { name, path: [], texts: [n.name.text], exact: n.name.text }, true);
            }
            if (ts.isCallExpression(n) || ts.isNewExpression(n)) {
                for (const on of this.helpers.callees(n)) n.arguments?.forEach((a, i) => {
                    if (this.classes.isKept(this.typeOf(a))) for (const l of this.landings(on, i)) for (const s of this.shared(a)) {
                        const both = meet(s, l.given, l.path);
                        if (both) add(a, both, this.calledOn(l.to, n));
                    }
                });
            }
            ts.forEachChild(n, visit);
        };
        this.sources.forEach(visit);
        return puts.get(name) ?? [];
    }

    /** `place`, and each but `past` that what it has once `since` ran goes on to, by what: `got`, and `this.low` by `this.low = got;`. `but`: one put that is none. */
    private reach(place: Place, since: ts.Node, but: ts.Expression, past: readonly Place[] = [], seen = new Set(past.map(p => this.keyOf(p)))): (readonly [Place, ts.Node])[] {
        seen.add(this.keyOf(place));
        const root = isLocal(place) ? rootOf(place.name) : null, out = root ? null : this.givenUp(place, { path: [], from: place, at: since, said: but }, place);
        const lines = out && linesTo(out, [since]);
        return [[place, since], ...this.putsOf(place.name).flatMap(p => {
            const at = p.value === but ? null : goesOn(place, p);
            if (!at || seen.has(this.keyOf(at)) || root && !runsAfter(since, root, [p.value]) || lines && !lines.some(l => this.helpers.mayRun(l, p.value))) return [];
            return this.reach(at, p.value, but, past, seen);
        })];
    }

    private readonly keys = new Map<ts.Symbol, number>();

    private keyOf({ name, path }: Place): string {
        if (!this.keys.has(name)) this.keys.set(name, this.keys.size);
        return `${this.keys.get(name)} ${path.join(".")}`;
    }

    /** Whether the put `p` may be of the object that `s` puts at `at`, before the line `out` takes that out of where it's from. */
    private mayMeet(s: Shared, at: ts.Node, out: ts.Node | null, p: Put): boolean {
        const there = spotOf(p.shared, p.value), left = this.givenUp(p.shared.from, p.shared, p.to);
        for (const [end, since, other] of [[out, [s.at, at], there], [left, [p.shared.at, there], at]] as const) {
            if (!end) continue;
            const lines = linesTo(end, since);
            if (!lines) return true;
            if (lines.some(l => inside(other, l))) return this.mayBeOne(s, at, p, there, end.parent, lines);
            if (lines.some(l => this.helpers.mayRun(l, other))) return true;
        }
        if (left) return false; // It took that one along
        if (!isLocal(s.from)) return true;
        const root = rootOf(s.from.name);
        return this.mayBeOne(s, at, p, there, root, [root]);
    }

    /** Whether the object of `a`, put at `at`, may be that of `put`, put at `to` before it, or by a variable's first value, both from one list as `lines` of `block` run. */
    private mayBeOne(a: Shared, at: ts.Node, { shared: b, first }: Pick<Put, "shared" | "first">, to: ts.Node, block: ts.Node, lines: readonly ts.Node[]): boolean {
        if (this.apart(a, b, (at.pos < to.pos ? between(at, to, block) : between(to, at, block)) ?? lines)) return false;
        const moved = lines.some(l => a.from.path.some((step, i) => step === "[]" && this.moves(l, { ...a.from, path: a.from.path.slice(0, i + 1) })));
        if (!moved && a.from.texts.some((text, i) => otherIndex(text, b.from.texts[i]))) return false;
        // Each turn of a loop has another
        const turn = moved || a.loose || b.loose ? null : a.turn && a.turn === b.turn ? rootOf(a.turn) : this.counting(a, at, b, to);
        const own = (s: Shared) => s.made?.every(d => inside(d, turn!)) ?? true;
        const root = turn && own(a) && own(b) && !runsAfter(turn.parent, block, [turn.parent]) ? turn : block;
        // (Of two puts the later one is refused)
        return !!runsAfter(to, root, [at]) || first && !!runsAfter(at, root, [to]);
    }

    /** Whether `a` and `b` can't be one object of a list by what each was asked, which nothing that `lines` do changes: `s.count < 3` and `s.count >= 3`. */
    private apart(a: Asked, b: Asked, lines: readonly ts.Node[] | null): boolean {
        const steady = ({ of, name }: Test) => {
            // (Another variable that `lines` declare, as an outer loop's, may be another each time)
            const other = (n: ts.Node): boolean => {
                const made = ts.isIdentifier(n) && n.text !== name ? this.checker.getSymbolAtLocation(n)?.valueDeclaration : undefined;
                return !!made && !inside(made, of) && lines!.some(l => inside(made, l)) || !!ts.forEachChild(n, other);
            };
            return this.helpers.steady(of) && !other(of) && !lines!.some(l => holdsWait(l) || this.helpers.doing(l, n => this.helpers.isAsked(n, of), []).length);
        };
        return !!lines && testsOf(a).some(p => testsOf(b).some(q => opposite(p, q) && steady(p) && steady(q)));
    }

    /** What a loop runs that counts the place of both up or down, `for (let i = 0; i < n; i++) this.low.push(this.bag[i]!);`. Null where a turn may have one again. */
    private counting(a: Shared, at: ts.Node, b: Shared, to: ts.Node): ts.Node | null {
        const text = a.from.exact, terms = text && text === b.from.exact ? /\[([\w+-]+)\]$/.exec(text)?.[1]!.split(/[+-]/) : null;
        let loop = at;
        while (!ts.isIterationStatement(loop, false)) {
            if (!loop.parent || ts.isFunctionLike(loop)) return null;
            loop = loop.parent;
        }
        if (!terms || ts.isForOfStatement(loop) || ts.isForInStatement(loop) || !inside(to, loop.statement) || counted(loop, text!.replace(/\[[^[\]]*\]$/, ""))) return null;
        const steps: ts.Node[] = [], find = (n: ts.Node): void => {
            if (terms.some(t => counts(n, t))) steps.push(n);
            ts.forEachChild(n, find);
        };
        for (const part of ts.isForStatement(loop) ? [loop.condition, loop.incrementor, loop.statement] : [loop]) if (part) find(part);
        const [step, more] = steps, by = step && steadyStep(step);
        if (!step || more || !by || terms.filter(t => t === by).length !== 1) return null;
        if (ts.isForStatement(loop) && loop.incrementor && inside(step, loop.incrementor)) return loop.statement;
        // while (i < n) { ...; i++; }
        const same = [at, to].every(n => n.end <= step.pos) || [at, to].every(n => n.pos >= step.end);
        return same && ts.isExpressionStatement(step.parent) && step.parent.parent === loop.statement && !goesRound(loop.statement) ? loop.statement : null;
    }

    /** What changes an object that `to` and what it shares it with both have, and so would be two in the match. */
    private changed(s: Shared, to: Place, whole: Place, value: ts.Expression): ts.Node | null {
        const { from } = s, struct = this.classes.structOfType(this.typeOf(s.said));
        if (struct && this.helpers.isSettled(struct)) return null;
        // this.cells = this.cells.filter(...): out of the one as it goes into the other
        if (from.name === to.name && same(from.path, to.path) && whole.exact !== undefined && from.texts.includes(whole.exact)) return null;
        // Once a place gives it up, what may still have it (`const slot = this.bag[0]!`), and what changes it by that
        let had: readonly Had[] = [];
        for (const place of [from, to]) {
            // (`got` of `got.push(this.bag[0]!); this.bag.splice(0, 1);` is what has it from there on)
            const by = this.givenUp(place, s, to), those = by && this.helpers.having.after(by, place.name, s.via).filter(h => place === to || h.name !== to.name);
            if (those && !those.length) return null;
            for (const { name } of those ?? []) {
                const around = rootOf(name), change = this.helpers.changesIn(around, name, 1).find(n => !!runsAfter(by!, around, [n]));
                if (change) return change;
            }
            if (!had.length && those) had = place.path.length ? those.map(h => ({ ...h, copied: false })) : those;
        }
        // (`const all = [...this.bag];` has the objects, and not the list)
        const within = had.length && had.every(h => h.copied) ? ["[]"] : [];
        if (!isLocal(from) && !isLocal(to)) {
            return this.helpers.changesAt(from.name, [...from.path, ...within], value) ?? this.helpers.changesAt(to.name, [...to.path, ...within], value) ?? this.changedOut(from)[0] ?? this.changedOut(to)[0] ?? null;
        }
        // A variable's object is changed where the variable is, and seen there
        const read = ts.isObjectLiteralExpression(s.at) && s.at.properties.find(ts.isSpreadAssignment) || s.at;
        const roots = [from, to].filter(isLocal).map(p => rootOf(p.name)), root = roots.find(r => roots.every(o => o.pos <= r.pos && o.end >= r.end)) ?? roots[0]!;
        for (const [one, other] of [[from, to], [to, from]] as const) {
            const out = this.changedOut(one, undefined, value).flatMap(c => this.helpers.doing(root, n => n === c, []));
            for (const n of [...this.helpers.changesIn(root, one.name, one.path.length + within.length + 1, [...one.path, ...within]), ...out]) {
                const since = inside(n, value) && inside(read, value) && read.end <= n.pos; // const mine = { ...this.bag, count: this.grow() };
                if (!since && !(n.pos <= value.pos && n.end >= value.end) && !runsAfter(value, root, [n]) || this.beforePut(n, s, to)) continue;
                if (isLocal(other) ? !runsAfter(n, root, this.uses(other, root)) : this.givenAfter(other, n)) continue;
                return ts.isAwaitExpression(n) ? this.helpers.whileWaiting(one.name, one.path.length + 1, undefined, one.path) ?? n : n;
            }
        }
        return null;
    }

    /**
     * Whether `place` is given another whole once the two share an object, before either changes it: `this.old = [...this.cells];
     * this.cells = [];`, or the rest of what a filter took out. That statement.
     */
    private takenOut(place: Place, s: Shared, to: Place): ts.Node | null {
        const by = this.givenUp(place, s, to);
        return by && !this.helpers.having.after(by, place.name, s.via).length ? by : null;
    }

    /** What changes, in `root` or anywhere, an object by a variable that took it out of `place`, after `since` if that's given: `const slot = this.bag.pop()!; slot.count += 1;`. */
    private changedOut(place: Place, root?: ts.Node, since?: ts.Node): ts.Node[] {
        const type = place.path.reduce<ts.Type | undefined>((t, name) => t && this.typeIn(t, name), this.checker.getTypeOfSymbol(place.name));
        return this.helpers.having.haveHad(place.name).flatMap(v => {
            if (since && this.helpers.having.goneBefore(v, since)) return [];
            // (`got.push(slot)` changes the list `got` is, and none of what is in it)
            const held = this.typeIn(this.checker.getTypeOfSymbol(v.name), "[]");
            return this.helpers.changesIn(root ?? rootOf(v.name), v.name, held && type && this.sameType(held, type) ? 2 : 1);
        });
    }

    /** The type of what is at the step `name` in one of `type`. */
    private typeIn(type: ts.Type, name: string): ts.Type | undefined {
        const of = this.checker.getNonNullableType(type);
        if (name !== "[]") {
            const field = of.getProperty(name);
            return field && this.checker.getTypeOfSymbol(field);
        }
        const held = this.checker.isArrayType(of) || /^(Readonly)?(Map|Set)$/.test(of.getSymbol()?.getName() ?? "") ? this.checker.getTypeArguments(of as ts.TypeReference) : [];
        return held[held.length - 1];
    }

    private sameType(a: ts.Type, b: ts.Type): boolean {
        const [p, q] = [a, b].map(t => this.checker.getNonNullableType(t)) as [ts.Type, ts.Type], struct = this.classes.structOfType(p);
        if (p === q || struct && struct === this.classes.structOfType(q)) return true;
        const [in1, in2] = [p, q].map(t => this.typeIn(t, "[]"));
        return !!in1 && !!in2 && this.sameType(in1, in2);
    }

    /** ...which a variable may still have. */
    private givenUp(place: Place, s: Shared, to: Place): ts.Node | null {
        const { from } = s, out = place === from ? takenBy(s.at) : null;
        if (out) return out;
        const changes = (n: ts.Node) => holdsWait(n) || [from, to].some(p => [...this.helpers.changesIn(n, p.name, p.path.length + 1, p.path), ...this.changedOut(p, n, s.spot ?? s.said)].some(c => !this.beforePut(c, s, to)));
        const given = this.nextGiven(place, s.at, changes, true, place === from && !s.path.length ? s.turn?.valueDeclaration ?? s.made?.[0] : undefined);
        if (given?.value && changes(given.value)) return null; // this.held = this.next(), which changes the one there first
        const still = given?.value && this.shared(given.value).some(v => [from, to].some(p => p.name === v.from.name && (begins(p.path, v.from.path) || begins(v.from.path, p.path)))
            && !this.apart(v, s, linesTo(given.by, [s.at])) && !this.otherOne(v, s, given.by));
        return given && !still ? given.by : null;
    }

    /** Whether what `v`, a list that takes the place's by `out`, has of it isn't the object of `s`: `for (const s of this.bag) if (s.count > 0) keep.push(s); else this.low.push(s); this.bag = keep;`. */
    private otherOne(v: Shared, s: Shared, out: ts.Node): boolean {
        const at = s.spot ?? s.said, there = v.spot, lines = there && linesTo(out, [s.at, at, there]);
        return !!lines && [at, there].every(n => lines.some(l => inside(n, l))) && at !== there && !this.mayBeOne(s, at, { shared: v, first: true }, there, out.parent, lines);
    }

    /**
     * Whether `n` changes what a loop's variable has, before the loop puts that in `to`: `for (const s of this.bag) { s.count += 1; this.low.push(s); }`.
     * The next turn changes another object.
     */
    private beforePut(n: ts.Node, s: Shared, to: Place): boolean {
        if (!s.turn || !this.helpers.changedAt(n, s.turn)) return false;
        const loop = rootOf(s.turn), put = s.spot ?? s.said;
        return n.pos >= loop.pos && n.end <= put.pos && put.end <= loop.end && !runsAfter(put, loop, [n])
            && !(ts.isCallExpression(n) && this.helpers.callees(n).some(m => [s.from, to].some(p => this.helpers.changesIn(m, p.name, p.path.length + 1, p.path).length)));
    }

    /**
     * The next statement sure to run after `from` that gives one of `texts` another whole, where none before it, nor `from`'s own (`itself`), is one that `stops`.
     * `made`: the variable that names what is there, by which a line may look it up.
     */
    private nextGiven(place: Place, from: ts.Node, stops: (n: ts.Node) => boolean, itself: boolean, made?: ts.Node): { readonly by: ts.Node; readonly value: ts.Expression | null } | null {
        const counts = (n: ts.Node, text: string) => this.helpers.doing(n, c => counted(c, text), []).length > 0;
        let at = from, texts = place.texts;
        while (at.parent && !ts.isBlock(at.parent) && !ts.isCaseOrDefaultClause(at.parent)) {
            if (ts.isFunctionLike(at)) return null;
            at = at.parent;
        }
        const ends = (n: ts.Node) => ts.isIterationStatement(n, false) && !jumpsTo(n); // By a return, in a turn before or after
        if (itself && (stops(at) || ends(at))) return null;
        texts = texts.filter(text => !counts(at, text));
        let past: ts.Node | null = null; // The loop or the switch that a jump may have left, so that no line of it is sure to run
        for (; at.parent && !ts.isFunctionLike(at); at = at.parent) {
            const up = at.parent;
            if (at === past) past = null;
            if (ts.isBlock(up) || ts.isCaseOrDefaultClause(up)) {
                for (const next of up.statements.slice(up.statements.indexOf(at as ts.Statement) + 1)) {
                    const out = past ? null : this.helpers.naming.takesOut(next), line = out && out.made === made ? out.line : past ? null : this.helpers.naming.takesOutOf(next, texts);
                    if (line) return { by: line, value: null };
                    const given = past ? null : givenBy(next, texts, place.exact);
                    if (given) return whereOf(next).every(e => this.helpers.steady(e)) ? given : null;
                    const to = jumpsTo(next);
                    if (!to || stops(next)) return null;
                    for (const of of to) if (!past || inside(past, of)) past = of;
                    const moved = this.moves(next, place); // this.bag[0] is another from here on
                    texts = texts.filter(text => !counted(next, text) && !counts(next, text) && !(moved && /[[(]/.test(text)));
                }
            } else if (ts.isIterationStatement(up, false)) {
                if (stops(up) || ends(up)) return null;
                texts = texts.filter(text => !/[[(]/.test(text)); // Another turn's this.cells[i] is another
                made = undefined;
            }
        }
        return null;
    }

    /** Whether `n` may have another element where `place` is, by a change of the list it's in. */
    private moves(n: ts.Node, place: Place): boolean {
        if (place.path[place.path.length - 1] !== "[]") return false;
        return this.helpers.doing(n, c => {
            const at = this.helpers.changedAt(c, place.name);
            return !!at && at.length === place.path.length && begins(at, place.path.slice(0, -1))
                && !(ts.isCallExpression(c) && (c.expression as ts.PropertyAccessExpression).name.text === "push");
        }, [place.name]).length > 0;
    }

    /** Whether `place` is given another whole after `n`, before anything reads what is in it: `this.bag = { ...changed };`. */
    private givenAfter(place: Place, n: ts.Node): boolean {
        const reads = (n: ts.Node) => this.helpers.leaves(n) || this.uses(place, n).length > 0;
        const given = this.nextGiven(place, n, reads, false);
        return !!given && !(given.value && reads(given.value)) && !this.helpers.having.after(given.by, place.name).length;
    }

    /** Where `root` reads what is at `place`, or something it is in. */
    private uses(place: Place, root: ts.Node): ts.Node[] {
        const found: ts.Node[] = [];
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && n !== (n.parent as Partial<ts.NamedDeclaration>).name && n.text === place.name.name
                || ts.isIdentifier(n) && ts.isPropertyAccessExpression(n.parent) && n.parent.name === n && n.text === place.name.name) {
                const symbol = ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
                if (symbol === place.name && this.isRead(n, place.path)) found.push(n);
            } else if (ts.isIdentifier(n) && n !== (n.parent as Partial<ts.NamedDeclaration>).name && this.helpers.naming.keepers(n).includes(place.name) && !onlyAsked(n)) {
                found.push(n); // const slot = this.bag[0]!; ... slot.count
            }
            ts.forEachChild(n, visit);
        };
        visit(root);
        return found;
    }

    private isRead(n: ts.Identifier, path: readonly string[]): boolean {
        let at: ts.Node = ts.isPropertyAccessExpression(n.parent) && n.parent.name === n ? n.parent : n;
        const steps: string[] = [];
        for (; ; at = at.parent) {
            const up = at.parent;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up)) continue;
            if (ts.isPropertyAccessExpression(up) && up.expression === at) {
                if (!ts.isCallExpression(up.parent) || up.parent.expression !== up) steps.push(up.name.text);
                else if (up.name.text === "get") {
                    steps.push("[]");
                    at = up;
                } else if (METHODS_BLIND.has(up.name.text)) return false;
                else break;
            } else if (ts.isElementAccessExpression(up) && up.expression === at) steps.push("[]");
            else break;
        }
        if (!begins(steps, path) && !begins(path, steps)) return false;
        const by = at.parent;
        if (ts.isBinaryExpression(by) && by.left === at && by.operatorToken.kind === ts.SyntaxKind.EqualsToken) return steps.length > path.length;
        return !onlyAsked(at);
    }

    // ---- How it's said ----

    /** ...where the one place gives it up, and a variable has it still. */
    private whyHad(s: Shared, to: Place, by: ts.Node): string | null {
        for (const place of [s.from, to]) {
            const out = this.givenUp(place, s, to), other = place === to ? s.from : to, why = out && this.whoHad(place, other.texts[other.texts.length - 1]!, out, s.via, by);
            if (why) return why;
        }
        return null;
    }

    /** The variable that may still have what `out` takes out of `place` once `into` has it, and is used after. `by`: what changes one. */
    private whoHad(place: Place, into: string, out: ts.Node, but: ts.Symbol | undefined, by?: ts.Node): string | undefined {
        const use = this.helpers.having.after(out, place.name, but)[0]?.use;
        if (!use) return undefined;
        const type = this.typeOf(use), name = this.classes.structOfType(type)?.said ?? (this.checker.isArrayType(type) ? "list" : "object"), held = this.elementOf(use)?.said;
        const what = place.path[place.path.length - 1] === "[]" && held ? `${use.text} may still have a ${held}` : `${use.text} may still have the ${name}`;
        return `${what} that ${place.texts[place.texts.length - 1]!} gives up on ${lineOf(out)}, and ${lineOf(use)} uses it after. The match would have one copy in ${use.text} and one in ${into}, and ${by ? lineOf(by) : "this"} changes `
            + `one of them, where TypeScript has one object. Read what you need of ${use.text} before ${lineOf(out)}, or look in ${into} from there on.`;
    }

    private why(s: Shared, to: Place, by: ts.Node, value: ts.Expression): string {
        const { from } = s, [into, of] = [to, from].map(p => p.texts[p.texts.length - 1]!) as [string, string];
        const line = lineOf(by) === lineOf(s.said) ? "the same line" : lineOf(by);
        const code = s.said.getText();
        if (!s.path.length || s.path[s.path.length - 1] === "[]" && (from.path[from.path.length - 1] !== "[]" || /[\])]$/.test(of))) return this.whyWhole(s, to, into, of, line, value);
        if (s.path[s.path.length - 1] === "[]") {
            const struct = this.elementOf(s.said), inside = this.checker.getTypeArguments(this.typeOf(s.said) as ts.TypeReference)[0], isLists = !!inside && this.checker.isArrayType(inside), name = struct?.said ?? (isLists ? "list" : "object");
            const why = `${into} gets a copy of each ${name} in ${of} here, where TypeScript has the same ones in both, and ${line} changes one. `;
            if (isLists && !code.includes("\n") && this.checker.isArrayType(this.typeOf(s.said))) return `${why}Copy each one: ${code}.map(c => [...c])`;
            if (!struct) return `${why}Loop over them, and put a new one of each in ${into}.`;
            const copy = struct.fields.length > FEW && !struct.plain ? "{ ...c }" : copyOf(struct, "c"), given = ts.isNewExpression(s.said) ? s.said.arguments![0]!.getText() : null;
            return why + (given ? `Copy each one: for (const [key, c] of ${given}) ${into}.set(key, ${copy});`
                : `Copy each one: ${code.includes("\n") ? "add " : code}.map(c => ${struct.plain ? copy : `(${copy})`})`) + `. For one ${name} in both, make ${name} a Simulated class.`;
        }
        const whole = ts.isObjectLiteralExpression(s.said) ? s.said.properties.find(ts.isSpreadAssignment)?.expression : s.said, last = s.path[s.path.length - 1]!;
        const why = (of.endsWith(`.${last}`) ? `${into} gets a copy of ${of} here, where TypeScript has the same one in both`
            : `${into} gets a copy of ${whole ? `${whole.getText()}.` : ""}${last} here, where TypeScript has the same one in it and in ${of}`) + `, and ${line} changes it. `;
        const struct = whole && this.classes.structOfType(this.typeOf(whole));
        const elsewhere = s.said.getSourceFile() !== s.at.getSourceFile() || s.said.pos < s.at.pos || s.said.end > s.at.end;
        if (!whole || !struct || /[\n(]/.test(whole.getText())) return `${why}Write the copy out, field by field, with a copy of each list and struct in it.`;
        const place = elsewhere ? ` in place of ${code}` : "", part = struct.fields.find(f => f.name === last);
        // A copy in a variable is given its own of that alone
        const made = ts.isIdentifier(whole) ? this.checker.getSymbolAtLocation(whole)?.valueDeclaration : undefined;
        if (part && made && ts.isVariableDeclaration(made) && made.initializer && ts.isObjectLiteralExpression(bare(made.initializer))) {
            const own = `${whole.getText()}.${part.name}`;
            return `${why}Give ${whole.getText()} its own first: ${own} = ${copyOfPart(part.type, own, [struct])};`;
        }
        if (struct.fields.length <= FEW) return `${why}Write the copy out${place}: ${copyOf(struct, whole.getText())}.`;
        const own = struct.fields.flatMap(f => isKept(f.type) ? [` copy.${f.name} = ${copyOfPart(f.type, `copy.${f.name}`, [struct])};`] : []);
        return `${why}Give the copy its own: const copy: ${struct.said} = { ...${whole.getText()} };${own.join("")} Then write { ...copy }${place || " here"}.`;
    }

    /** ...of one object that two places get: `this.low.push(this.bag[0]!); this.high.push(this.bag[0]!); this.bag = [];`. Null where the code names a list of them. */
    private whyToo(s: Shared, to: Place, by: ts.Node): string | null {
        const struct = this.classes.structOfType(this.typeOf(s.said)), [into, of] = [to, s.from].map(p => p.texts[p.texts.length - 1]!) as [string, string];
        if (!struct || /[\n(]/.test(s.said.getText())) return null;
        const code = s.said.getText().replace(/!$/, ""), copy = copyOf(struct, code), name = struct.said;
        if (s.from.name === to.name && same(s.from.path, to.path)) {
            return `${into} may get ${code} twice, which is two copies in the match and one ${name} in TypeScript, and ${lineOf(by)} changes it. Put it there once, or put one of its own: ${copy}.`;
        }
        const from = s.from.exact ?? of, list = from === of && !/[\])]$/.test(of) && s.from.path[s.from.path.length - 1] === "[]" && !this.inMap(s.said);
        const end = `, or give ${into} one of its own: ${copy}. For one ${name} in both, make ${name} a Simulated class.`;
        if (!s.also) return `${into} has a copy of ${from} by this, where TypeScript has one ${name} in both, and ${lineOf(by)} changes it. Use ${from}${end}`;
        return `${into} and ${from} may both get ${code}, a copy each in the match where TypeScript has one ${name}, and ${lineOf(by)} changes one. `
            + `${list ? `Keep its place in ${of} (a number, like at: i32 = 0) and use ${of}[this.at]` : `Use ${from}`}${end}`;
    }

    /** ...of an object put whole in a second place: `this.held = this.bag[0]!`, `this.last = this.hand`. */
    private whyWhole(s: Shared, to: Place, into: string, of: string, line: string, value: ts.Expression): string {
        const type = this.typeOf(s.said), struct = this.classes.structOfType(type), code = written(s.said);
        const from = s.from.exact ?? of, name = struct?.said ?? (this.checker.isArrayType(type) ? "list" : type.getSymbol()?.getName() ?? "object");
        const why = `${into} gets a copy of ${from === code || !s.from.exact ? code : from} here, where TypeScript has one ${name} in both, and ${line} changes it. `;
        // this.byId.get(3) ?? { x: 0, y: 0 }: a copy is one of either
        const either = ts.isConditionalExpression(bare(value)) || ts.isBinaryExpression(bare(value)), text = (either ? value : s.said).getText().replace(/!$/, "");
        if (!struct) return `${why}Copy it, ${name === "list" ? this.checker.isArrayType(this.typeIn(type, "[]")!) ? `${text}.map(c => [...c])` : `[...${text}]` : `new ${name.replace("Readonly", "")}(${text})`}, or use ${text} itself.`;
        // One that a list has is found there again by its place
        const list = /^(.*)\[[^\]]*\]$/.exec(from)?.[1] ?? /^(.*)\.(?:find|get)\(.*\)$/.exec(from)?.[1] ?? (s.from.path[s.from.path.length - 1] === "[]" ? of : null);
        const map = !!list && (/\.get\([^()]*\)$/.test(from) || s.from.path[s.from.path.length - 1] === "[]" && this.inMap(s.said));
        const keep = isLocal(s.from) && !isLocal(to) ? `Use ${into} from here on` : map ? `Keep its key and use ${list}.get(key)!` : list ? `Keep its place in ${list} (a number, like at: i32 = 0) and use ${list}[this.at]` : `Use ${from}`;
        const copy = struct.plain ? copyOf(struct, text) : either ? `{ ...(${text}) }` : /[\n(]/.test(text) ? `{ ...${text}! }` : copyOf(struct, text);
        return `${why}${keep}, or give ${into} one of its own: ${copy}. For one ${name} in both, make ${name} a Simulated class.`;
    }

    /** Whether the object that `e` is is one that a Map has. */
    private inMap(e: ts.Expression): boolean {
        const named = this.classes.named(bare(e)), of = bare(named?.of ?? e);
        if (named?.each) return !this.checker.isArrayType(this.typeOf(of));
        return ts.isCallExpression(of) && ts.isPropertyAccessExpression(of.expression) && of.expression.name.text === "get";
    }

    /** The struct that a list or a Map, which `e` is or copies, has. */
    private elementOf(e: ts.Expression): SimStruct | undefined {
        const of = ts.isNewExpression(e) ? e.arguments?.[0] : e, type = of && this.typeOf(of);
        const held = type && (this.checker.getTypeArguments(type as ts.TypeReference) ?? []);
        return held?.length ? this.classes.structOfType(held[held.length - 1]!) : undefined;
    }

    private typeOf(e: ts.Expression): ts.Type {
        return this.checker.getNonNullableType(this.checker.getTypeAtLocation(e));
    }
}

function lineOf(n: ts.Node): string {
    const file = n.getSourceFile();
    return `${file.fileName.replace(/^.*[\\/]/, "")}:${file.getLineAndCharacterOfPosition(n.getStart(file)).line + 1}`;
}

/** The values `n` puts somewhere, as written. */
function values(n: ts.Node): readonly ts.Expression[] {
    if (ts.isBinaryExpression(n)) return n.operatorToken.kind === ts.SyntaxKind.EqualsToken ? [n.right] : [];
    if (!ts.isCallExpression(n) || !ts.isPropertyAccessExpression(n.expression)) return [];
    const name = n.expression.name.text, value = name === "splice" ? n.arguments[2] : name === "set" ? n.arguments[1] : undefined;
    return name === "push" ? n.arguments : value ? [value] : [];
}

/** Where in `value` the variable that `is` finds is, whole: [] for `unit`, ["at"] for `{ at: unit }`, ["[]"] for `[unit]`. */
function carried(value: ts.Expression, is: (n: ts.Identifier) => boolean, path: readonly string[] = []): (readonly string[])[] {
    const e = bare(value);
    if (ts.isIdentifier(e)) return is(e) ? [path] : [];
    if (ts.isConditionalExpression(e)) return [...carried(e.whenTrue, is, path), ...carried(e.whenFalse, is, path)];
    if (ts.isBinaryExpression(e)) return [...carried(e.left, is, path), ...carried(e.right, is, path)];
    if (ts.isArrayLiteralExpression(e)) return e.elements.flatMap(x => ts.isSpreadElement(x) ? [] : carried(x, is, [...path, "[]"]));
    if (!ts.isObjectLiteralExpression(e)) return [];
    return e.properties.flatMap(p => ts.isPropertyAssignment(p) && !ts.isComputedPropertyName(p.name) ? carried(p.initializer, is, [...path, p.name.text])
        : ts.isShorthandPropertyAssignment(p) && is(p.name) ? [[...path, p.name.text]] : []);
}

/** What `list` shares, seen from one step into it, `said`: `list.name`, or one of its elements. `text`: the code of that, where it says which. */
function inner(list: readonly Shared[], name: string, text?: string, said?: ts.Expression): Shared[] {
    return list.flatMap((s): Shared[] => s.path.length === 0 ? [{ ...s, from: step(s.from, name, text), said: said ?? s.said }] : s.path[0] !== name ? []
        : [{ ...s, path: s.path.slice(1), ...(s.path.length === 1 ? { loose: true, turn: undefined, spot: undefined, ...(said ? { said } : {}) } : {}) }]);
}

/** ...as the variable `name` of a loop over it has it, at `e`. */
function ofTurn(s: Shared, name: ts.Symbol, e: ts.Node): Shared {
    return s.path.length ? s : { ...s, turn: name, spot: e, made: [], loose: false };
}

/** Where `s`, of `value`, is put. */
function spotOf(s: Shared, value: ts.Expression): ts.Node {
    return [s.spot, s.said].find(n => n && inside(n, value)) ?? s.spot ?? value;
}

/** Where the object at `place` is once `put` has put what it's in, or null where it takes something else. */
function goesOn(place: Place, { shared: { from }, to }: Put): Place | null {
    if (begins(place.path, from.path)) return place.path.slice(from.path.length).reduce((p, name) => step(p, name), to);
    return begins(from.path, place.path) ? to : null;
}

/** The lines from the first that one of `since` is in to `out`, all of one block. Null where they're not. */
function linesTo(out: ts.Node, since: readonly ts.Node[]): readonly ts.Statement[] | null {
    const all: readonly ts.Statement[] = ts.isBlock(out.parent) || ts.isCaseOrDefaultClause(out.parent) ? out.parent.statements : [];
    const first = all.findIndex(l => since.some(n => inside(n, l))), last = all.indexOf(out as ts.Statement);
    return first < 0 || first > last ? null : all.slice(first, last);
}

/** What runs in `root` from the line that `a` is in until `b` does, a later line's. Null where a loop in `root` runs both. */
function between(a: ts.Node, b: ts.Node, root: ts.Node): readonly ts.Node[] | null {
    const last: ts.Node[] = [];
    let found: readonly ts.Node[] | null = null;
    for (let at = b; at !== root && at.parent; at = at.parent) {
        const up = at.parent;
        found ??= linesTo(at, [a]);
        if (ts.isIterationStatement(up, false) || ts.isFunctionLike(up)) {
            if (found && up !== root) return null;
            last.push(up);
        } else if (!found && (ts.isBlock(up) || ts.isCaseOrDefaultClause(up))) last.push(...up.statements.slice(0, up.statements.indexOf(at as ts.Statement)));
        else if (ts.isIfStatement(up)) last.push(up.expression);
    }
    return found?.length ? [...found, ...last] : null;
}

/** Whether two places in a list are written with other numbers or keys: `this.bag[0]` and `this.bag[1]`. */
function otherIndex(a: string, b: string | undefined): boolean {
    const [p, q] = [a, b ?? ""].map(text => /^(.*)(?:\[(\d+)\]|\.get\((-?\d+|"[^"\\]*")\))$/.exec(text));
    return !!p && !!q && p[1] === q[1] && (p[2] ?? p[3]) !== (q[2] ?? q[3]);
}

/** Whether `n` itself gives the variable `name` another value. */
function counts(n: ts.Node, name: string): boolean {
    const place = ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment ? n.left
        : (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n)) && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken) ? n.operand : null;
    return place !== null && written(place) === name;
}

/** The variable that `n` counts by one number each time: `i++`, `i -= 2`. */
function steadyStep(n: ts.Node): string | null {
    if (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n)) return written(n.operand);
    if (!ts.isBinaryExpression(n) || ![ts.SyntaxKind.PlusEqualsToken, ts.SyntaxKind.MinusEqualsToken].includes(n.operatorToken.kind)) return null;
    return ts.isNumericLiteral(n.right) && Number(n.right.text) >= 1 ? written(n.left) : null;
}

/** Whether a `continue` in `n` starts the next turn of the loop it's what runs of. */
function goesRound(n: ts.Node): boolean {
    return ts.isContinueStatement(n) || !ts.isIterationStatement(n, false) && !ts.isFunctionLike(n) && !!ts.forEachChild(n, goesRound);
}

/** ...from the value it is put in, as `name`. */
function under(name: string, list: readonly Shared[]): Shared[] {
    return list.map(s => ({ ...s, path: [name, ...s.path] }));
}

/** What is at `name` in what is at `place`. */
function step(place: Place, name: string, text?: string): Place {
    const { exact, ...rest } = place, now = text ?? (name !== "[]" && exact !== undefined ? `${exact}.${name}` : undefined);
    return { ...rest, path: [...place.path, name], ...(now === undefined ? {} : { texts: [...place.texts, now], exact: now }) };
}

/** What a value shares at `s.path`, where what is at `given` in it goes on to `path` in another. */
function meet(s: Shared, given: readonly string[], path: readonly string[]): Shared | null {
    if (begins(given, s.path)) return { ...s, from: given.slice(s.path.length).reduce((p, name) => step(p, name), s.from), path };
    return begins(s.path, given) ? { ...s, path: [...path, ...s.path.slice(given.length)] } : null;
}

/** Whether a kept value of `type` is an object that TypeScript puts in two places as one. */
export function isKept(type: PType): boolean {
    type = valueOf(type);
    return type.k === "struct" || type.k === "list" || type.k === "map" || type.k === "set";
}

/** A new struct like `from`, with nothing of it in common. */
function copyOf(struct: SimStruct, from: string, within: readonly SimStruct[] = []): string {
    if (struct.plain) return `new ${struct.family?.kinds[0]?.cls.name ?? struct.said}(...)`;
    if (within.includes(struct) || !struct.fields.some(f => isKept(f.type))) return `{ ...${from} }`;
    return `{ ${struct.fields.map(f => `${f.name}: ${copyOfPart(f.type, `${from}.${f.name}`, [...within, struct])}`).join(", ")} }`;
}

function copyOfPart(type: PType, of: string, within: readonly SimStruct[]): string {
    if (type.k === "maybe") return isKept(type) ? `${of} && ${copyOfPart(type.of, of, within)}` : of;
    if (type.k === "struct") return copyOf(type.of, of, within);
    if (type.k === "map" || type.k === "set") return `new ${type.k === "map" ? "Map" : "Set"}(${of})`;
    if (type.k !== "list") return of;
    const each = "cdefg"[within.length] ?? "x", copy = type.of.k === "struct" ? copyOf(type.of.of, each, within) : type.of.k === "list" ? `[...${each}]` : "";
    return copy ? `${of}.map(${each} => ${copy.startsWith("{") ? `(${copy})` : copy})` : `[...${of}]`;
}

function isLocal(place: Place): boolean {
    return !!(place.name.flags & ts.SymbolFlags.Variable) && !ts.isSourceFile(rootOf(place.name)); // (One outside the classes is there for all of them, as a field is)
}

/** Where a variable is: what declares it, and all that can name it. A loop's, which each turn has its own of: what the loop runs. */
function rootOf(name: ts.Symbol): ts.Node {
    let at: ts.Node = name.valueDeclaration!.parent;
    while (!ts.isBlock(at) && !ts.isCaseBlock(at) && !ts.isIterationStatement(at, false) && !ts.isFunctionLike(at) && at.parent) at = at.parent;
    return ts.isForOfStatement(at) ? at.statement : at;
}

function blockOf(node: ts.Node): ts.Node {
    while (!ts.isBlock(node) && !ts.isCaseBlock(node) && !ts.isFunctionLike(node) && node.parent) node = node.parent;
    return node;
}

export function bare(node: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)
        || ts.isAwaitExpression(node)) node = node.expression;
    return node;
}

/** An expression's code, the same for each way to write one place. */
export function written(e: ts.Expression): string {
    return bare(e).getText().replace(/\s+|!(?!=)/g, "");
}

/** Whether the object that `...of` is in writes the field `name` after it: `{ ...slot, count: 1 }` has nothing of slot's count. */
export function isReplaced(of: ts.SpreadAssignment, name: string): boolean {
    const { properties } = of.parent;
    return properties.slice(properties.indexOf(of) + 1).some(p => !ts.isSpreadAssignment(p) && p.name && (ts.isIdentifier(p.name) || ts.isStringLiteral(p.name)) && p.name.text === name);
}

/** What a function gives: each `return`'s value, and none of a function's in it. */
export function returnsOf(f: ts.Node): ts.Expression[] {
    const body = (f as ts.FunctionLikeDeclaration).body, found: ts.Expression[] = [];
    if (!body) return found;
    if (!ts.isBlock(body)) return [body];
    const visit = (n: ts.Node): void => {
        if (ts.isFunctionLike(n)) return;
        if (ts.isReturnStatement(n) && n.expression) found.push(n.expression);
        ts.forEachChild(n, visit);
    };
    visit(body);
    return found;
}

function holdsWait(n: ts.Node): boolean {
    return ts.isAwaitExpression(n) || !!ts.forEachChild(n, holdsWait);
}

/** What of the statement `n` says which place it's about: `this.bag` and `i` of `this.bag.splice(i, 1);`. */
export function whereOf(n: ts.Statement): readonly ts.Node[] {
    const line = ts.isExpressionStatement(n) ? bare(n.expression) : n;
    if (ts.isBinaryExpression(line)) return [line.left];
    return ts.isCallExpression(line) ? [line.expression, ...ts.isPropertyAccessExpression(line.expression) && line.expression.name.text === "set" ? line.arguments.slice(0, 1) : line.arguments] : [];
}

/** `itself`: the object as the code writes it. A list that is emptied is the same list. */
function givenBy(n: ts.Node, texts: readonly string[], itself: string | undefined): { readonly by: ts.Node; readonly value: ts.Expression | null } | null {
    if (!ts.isExpressionStatement(n)) return null;
    const e = n.expression;
    if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken) {
        const left = written(e.left);
        return texts.includes(left) ? { by: n, value: e.right } : /^0$/.test(e.right.getText()) && texts.some(text => text !== itself && left === `${text}.length`) ? { by: n, value: null } : null;
    }
    if (!ts.isCallExpression(e) || !ts.isPropertyAccessExpression(e.expression)) return null;
    const on = written(e.expression.expression), [key, value] = e.arguments;
    const gone = (text: string) => texts.includes(text) ? { by: n, value: null } : null;
    switch (e.expression.name.text) {
    case "clear": return on === itself ? null : gone(on);
    case "shift": return gone(`${on}[0]`);
    case "pop": return gone(`${on}[${on}.length-1]`);
    case "delete": return key ? gone(`${on}.get(${written(key)})`) : null;
    case "splice": {
        const at = key && written(key), found = at?.startsWith(`${on}.findIndex(`) ? `${on}.find(${at.slice(on.length + 11)}` : null;
        return at && value && e.arguments.length === 2 && written(value) === "1" ? gone(`${on}[${at}]`) ?? (found ? gone(found) : null) : null;
    }
    }
    return e.expression.name.text === "set" && key && value && texts.includes(`${on}.get(${written(key)})`) ? { by: n, value } : null;
}

/** Whether `n` gives a variable that `text` finds an element by another value. */
export function counted(n: ts.Node, text: string): boolean {
    if (!/[[(]/.test(text)) return false;
    const place = ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment ? n.left
        : ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n) ? n.operand : null;
    return place !== null && text.slice(text.search(/[[(]/)).includes(written(place)) || !!ts.forEachChild(n, c => counted(c, text));
}

/** The loops and the switches that a jump in `n` may leave, or start the next turn of. Null where one ends the method. */
function jumpsTo(n: ts.Node): ts.Node[] | null {
    if (ts.isReturnStatement(n) || ts.isThrowStatement(n)) return null;
    const found: ts.Node[] = [];
    if (ts.isBreakOrContinueStatement(n)) {
        let of: ts.Node = n.parent;
        while (of.parent && !ts.isIterationStatement(of, false) && !(ts.isBreakStatement(n) && ts.isSwitchStatement(of))) of = of.parent;
        return n.label ? null : [of];
    }
    let ends = false;
    if (!ts.isFunctionLike(n)) ts.forEachChild(n, c => {
        const of = jumpsTo(c);
        if (of) found.push(...of.filter(l => !inside(l, n)));
        else ends = true;
    });
    return ends ? null : found;
}

const OPPOSITES: ReadonlyMap<ts.SyntaxKind, ts.SyntaxKind> = new Map([
    [ts.SyntaxKind.LessThanToken, ts.SyntaxKind.GreaterThanEqualsToken], [ts.SyntaxKind.GreaterThanToken, ts.SyntaxKind.LessThanEqualsToken],
    [ts.SyntaxKind.EqualsEqualsEqualsToken, ts.SyntaxKind.ExclamationEqualsEqualsToken],
]);

/** Whether no item passes both of two filters: `c => c.hp > 0` and `c => c.hp <= 0`, `c => c.open` and `c => !c.open`. */
export function apart(a: ts.Expression, b: ts.Expression): boolean {
    const [p, q] = [testOf(a), testOf(b)];
    return !!p && !!q && opposite(p, q);
}

/** Whether no object can have been asked both. */
function opposite(a: Test, b: Test): boolean {
    const [p, q] = [a, b].map(({ of, name, not }) => {
        for (of = bare(of); ts.isPrefixUnaryExpression(of) && of.operator === ts.SyntaxKind.ExclamationToken; of = bare(of.operand)) not = !not;
        return { of, name, not };
    }) as [Test, Test];
    const text = (e: ts.Expression, { name }: Test) => written(e).replace(new RegExp(`(?<![\\w$.])${name.replace(/\$/g, "\\$&")}(?![\\w$])`, "g"), "$x");
    if (p.not || q.not) return p.not !== q.not && text(p.of, p) === text(q.of, q);
    if (!ts.isBinaryExpression(p.of) || !ts.isBinaryExpression(q.of) || text(p.of.left, p) !== text(q.of.left, q) || text(p.of.right, p) !== text(q.of.right, q)) return false;
    const [one, other] = [p.of, q.of].map(e => e.operatorToken.kind) as [ts.SyntaxKind, ts.SyntaxKind];
    return OPPOSITES.get(one) === other || OPPOSITES.get(other) === one;
}

function testOf(filter: ts.Expression): Test | null {
    const f = bare(filter);
    return ts.isArrowFunction(f) && !ts.isBlock(f.body) && f.parameters.length === 1 ? { of: f.body, name: f.parameters[0]!.name.getText(), not: false } : null;
}

/** What `s` was asked on its way to where it's put: `s.count < 3` of `for (const s of this.bag) if (s.count < 3) low.push(s);`. */
function testsOf(s: Asked): Test[] {
    const filter = s.by && testOf(s.by), found = filter ? [filter] : [];
    const name = s.turn ?? s.via ?? (s.from && isLocal(s.from) ? s.from.name : undefined), spot = s.spot ?? (s.via ? undefined : s.said);
    if (name && spot) for (let at = spot, root = rootOf(name); at !== root && at.parent; at = at.parent) {
        const up = at.parent;
        if (ts.isIfStatement(up) && at !== up.expression) found.push({ of: up.expression, name: name.name, not: at === up.elseStatement });
    }
    return found;
}
