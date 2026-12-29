// What of a value is the same object as one another place has. TypeScript puts an object in two places by its reference
// (`this.low = this.cells.filter(c => c.hp < 5)`, `{ ...this.bag }`'s list, what a method returns of a list it was given),
// and the match a copy in each. Both are the same until one of them is changed: that is found here, and refused.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import { runsAfter } from "./flow.js";
import { onlyAsked, type Helpers } from "./helpers.js";
import type { PType, SimStruct } from "./model.js";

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
    /** The part of the code to write as a copy: `[...items]`'s items, a filter's call, `{ ...bag }`. */
    readonly said: ts.Expression;
}

/** Where a method puts what is at `given` in its parameter: at `path` in `to`. */
interface Landing {
    readonly given: readonly string[];
    readonly path: readonly string[];
    readonly to: Place;
}

/** What is refused: where, and why. */
export interface Halved {
    readonly at: ts.Node;
    readonly said: string;
}

const METHODS_KEEPING = new Set(["filter", "slice", "values"]);
/** A struct of more fields than these is long to write out. */
const FEW = 4;
/** A container's methods that read nothing in its elements. */
const METHODS_BLIND = new Set(["push", "clear", "add", "set", "delete", "has"]);
const same = (a: readonly string[], b: readonly string[]) => a.length === b.length && begins(a, b);
/** Whether `a` begins with `b`. */
const begins = (a: readonly string[], b: readonly string[]) => b.every((step, i) => a[i] === step);

export class Sharing {
    private readonly busy = new Set<ts.Node>();
    private readonly landed = new Map<ts.Node, Map<number, readonly Landing[]>>();

    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes, private readonly helpers: Helpers) {}

    // ---- What a value shares ----

    /** The objects in what `node` gives that a place has too, itself among them (`path` []) where it is no new one. */
    private shared(node: ts.Expression): Shared[] {
        const e = bare(node);
        if (this.busy.has(e)) return []; // A list made of itself, a method that calls itself
        this.busy.add(e);
        try {
            return this.read(e);
        } finally {
            this.busy.delete(e);
        }
    }

    private read(e: ts.Expression): Shared[] {
        if (ts.isConditionalExpression(e)) return [...this.shared(e.whenTrue), ...this.shared(e.whenFalse)];
        if (ts.isBinaryExpression(e)) return [...this.shared(e.left), ...this.shared(e.right)];
        if (ts.isArrayLiteralExpression(e)) {
            return e.elements.flatMap(x => ts.isSpreadElement(x) ? this.kept(x.expression, bare(x.expression)) : under("[]", this.shared(x)));
        }
        if (ts.isObjectLiteralExpression(e)) {
            return e.properties.flatMap(p => ts.isSpreadAssignment(p) ? this.parts(p.expression, e)
                : ts.isPropertyAssignment(p) && !ts.isComputedPropertyName(p.name) ? under(p.name.text, this.shared(p.initializer)) : []);
        }
        if (ts.isNewExpression(e)) {
            const [of] = e.arguments ?? [];
            return of && ts.isIdentifier(e.expression) && ["Map", "Set"].includes(e.expression.text) ? this.kept(of, e) : [];
        }
        if (ts.isIdentifier(e)) return this.variable(e);
        if (ts.isPropertyAccessExpression(e)) {
            const field = this.checker.getSymbolAtLocation(e.name);
            if (!field) return [];
            if (field.flags & ts.SymbolFlags.Accessor) return this.returned(e);
            if (this.within(e.expression)) return inner(this.shared(e.expression), e.name.text);
            const text = written(e);
            return [{ path: [], from: { name: field, path: [], texts: [text], exact: text }, at: e, said: e }];
        }
        if (ts.isElementAccessExpression(e)) return inner(this.shared(e.expression), "[]", written(e));
        if (!ts.isCallExpression(e)) return [];
        if (ts.isPropertyAccessExpression(e.expression)) {
            const on = e.expression.expression, name = e.expression.name.text, f = e.arguments[0];
            const type = this.typeOf(on), kind = this.checker.isArrayType(type) ? "list" : type.getSymbol()?.getName();
            if (kind === "list" || kind === "Map" || kind === "ReadonlyMap") {
                if (METHODS_KEEPING.has(name)) {
                    const kept = this.kept(on, e);
                    return name === "filter" && f ? kept.map(s => s.at === e ? { ...s, by: f } : s) : kept;
                }
                if (name === "get") return inner(this.shared(on), "[]", written(e));
                if (name === "find" || name === "reduce") return inner(this.shared(on), "[]");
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
        const struct = this.classes.structOfType(this.typeOf(e));
        if (struct) return !struct.plain;
        const kind = this.classes.classOf(this.typeOf(e).getSymbol())?.kind;
        return kind === "event" || kind === "input";
    }

    private variable(e: ts.Identifier): Shared[] {
        const name = this.checker.getSymbolAtLocation(e), made = name?.valueDeclaration;
        if (!name || !made) return [];
        const own: Shared = { path: [], from: { name, path: [], texts: [e.text], exact: e.text }, at: e, said: e };
        if (ts.isParameter(made)) {
            // A list's function's item: `cells.map(c => ({ ...c }))`
            const f = made.parent, call = ts.isArrowFunction(f) && ts.isCallExpression(f.parent) ? f.parent : null;
            if (!call || !ts.isPropertyAccessExpression(call.expression)) return [own];
            return f.parameters.indexOf(made) === (call.expression.name.text === "reduce" ? 1 : 0) ? inner(this.shared(call.expression.expression), "[]") : [];
        }
        let at: ts.Node = made;
        while (ts.isBindingElement(at) || ts.isArrayBindingPattern(at)) at = at.parent; // for (const [id, cell] of this.byId)
        if (!ts.isVariableDeclaration(at)) return [own];
        const loop = at.parent.parent;
        if (ts.isForOfStatement(loop)) return [own, ...inner(this.shared(loop.expression), "[]")];
        const given: Shared[] = at.initializer ? this.shared(at.initializer) : [];
        const visit = (n: ts.Node): void => {
            if (ts.isBinaryExpression(n) && n.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isIdentifier(n.left)
                && this.checker.getSymbolAtLocation(n.left) === name) given.push(...this.shared(n.right));
            ts.forEachChild(n, visit);
        };
        if (at.parent.flags & ts.NodeFlags.Let) visit(blockOf(at));
        // const copy = { ...this.bag }; copy.items = [...copy.items];
        return [own, ...given.filter(s => {
            const part = s.path.reduce((p, name) => step(p, name), own.from), taken = s.path.length ? this.takenOut(part, s, part) : null;
            return !taken || taken.end > e.pos;
        })];
    }

    /** The elements a new list or Map has of `of`'s, `said` what makes it. */
    private kept(of: ts.Expression, said: ts.Expression): Shared[] {
        const type = this.typeOf(of);
        const held = this.checker.isArrayType(type) ? this.checker.getTypeArguments(type as ts.TypeReference)[0]
            : type.getSymbol()?.getName().endsWith("Map") ? this.checker.getTypeArguments(type as ts.TypeReference)[1] : undefined;
        // A Map's value is changed by setting another, but for one of a plain class: its methods change it where it is
        if (!held || !this.isObject(held) || !this.checker.isArrayType(type) && !this.classes.structOfType(held)?.plain) return [];
        return this.shared(of).flatMap((s): Shared[] => s.path.length === 0 ? [{ ...s, path: ["[]"], from: step(s.from, "[]"), said, at: said }]
            : s.path[0] === "[]" ? [{ ...s, said }] : []);
    }

    /** The lists and structs in `of` that `{ ...of }`, `said`, has too: its other fields are its own. */
    private parts(of: ts.Expression, said: ts.Expression): Shared[] {
        const struct = this.classes.structOfType(this.typeOf(of));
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
        if (ts.isBinaryExpression(n)) return n.operatorToken.kind === ts.SyntaxKind.EqualsToken ? [{ value: n.right, to: this.places(n.left) }] : [];
        if (!ts.isCallExpression(n) || !ts.isPropertyAccessExpression(n.expression)) return [];
        const { expression: on, name: { text: name } } = n.expression;
        const value = name === "push" ? n.arguments[0] : name === "splice" ? n.arguments[2] : name === "set" ? n.arguments[1] : undefined;
        if (!value) return [];
        const to = this.places(on).map(p => step(p, "[]", name === "set" ? `${written(on)}.get(${written(n.arguments[0]!)})` : undefined));
        return (name === "push" ? [...n.arguments] : [value]).map(value => ({ value, to }));
    }

    private places(e: ts.Expression): Place[] {
        return this.shared(e).flatMap(s => s.path.length ? [] : [s.from]);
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
            for (const { value, to } of this.put(n)) {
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

    /** ...have the variable `name` start as `value`, a struct (a list's are Lowerer.unchangedFrom's). */
    halvedIn(name: ts.Identifier, value: ts.Expression): Halved | null {
        const symbol = this.checker.getSymbolAtLocation(name);
        return symbol ? this.halved(value, [{ name: symbol, path: [], texts: [name.text], exact: name.text }], this.shared(value)) : null;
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
        for (const s of all) {
            if (!s.path.length) continue; // The whole is Lowerer.notShared's
            for (const place of places) {
                const to = s.path.reduce((p, name) => step(p, name), place);
                const by = this.changed(s, to, place, value);
                if (by) return { at: value, said: this.why(s, to, by) };
            }
        }
        return null;
    }

    /** What changes an object that `to` and what it shares it with both have, and so would be two in the match. */
    private changed(s: Shared, to: Place, whole: Place, value: ts.Expression): ts.Node | null {
        const { from } = s;
        // this.cells = this.cells.filter(...): out of the one as it goes into the other
        if (from.name === to.name && same(from.path, to.path) && whole.exact !== undefined && from.texts.includes(whole.exact)) return null;
        if (this.takenOut(from, s, to) || this.takenOut(to, s, to)) return null;
        if (!isLocal(from) && !isLocal(to)) return this.helpers.changesAt(from.name, from.path, value) ?? this.helpers.changesAt(to.name, to.path, value);
        // A variable's object is changed where the variable is, and seen there
        const roots = [from, to].filter(isLocal).map(p => rootOf(p.name)), root = roots.find(r => roots.every(o => o.pos <= r.pos && o.end >= r.end)) ?? roots[0]!;
        for (const [one, other] of [[from, to], [to, from]] as const) {
            for (const n of this.helpers.changesIn(root, one.name, one.path.length + 1, one.path)) {
                if (!(n.pos <= value.pos && n.end >= value.end) && !runsAfter(value, root, [n])) continue;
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
        const { from } = s;
        const changes = (n: ts.Node) => holdsWait(n) || [from, to].some(p => this.helpers.changesIn(n, p.name, p.path.length + 1, p.path).length > 0);
        const given = nextGiven(place.texts, s.at, changes, true);
        const still = given?.value && this.shared(given.value).some(v => [from, to].some(p => p.name === v.from.name && (begins(p.path, v.from.path) || begins(v.from.path, p.path)))
            && !(v.by && s.by && apart(v.by, s.by)));
        return given && !still ? given.by : null;
    }

    /** Whether `place` is given another whole after `n`, before anything reads what is in it: `this.bag = { ...changed };`. */
    private givenAfter(place: Place, n: ts.Node): boolean {
        const reads = (n: ts.Node) => this.helpers.leaves(n) || this.uses(place, n).length > 0;
        const given = nextGiven(place.texts, n, reads, false);
        return !!given && !(given.value && reads(given.value));
    }

    /** Where `root` reads what is at `place`, or something it is in. */
    private uses(place: Place, root: ts.Node): ts.Node[] {
        const found: ts.Node[] = [];
        const visit = (n: ts.Node): void => {
            if (ts.isIdentifier(n) && n !== (n.parent as Partial<ts.NamedDeclaration>).name && n.text === place.name.name
                || ts.isIdentifier(n) && ts.isPropertyAccessExpression(n.parent) && n.parent.name === n && n.text === place.name.name) {
                const symbol = ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
                if (symbol === place.name && this.isRead(n, place.path)) found.push(n);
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

    private why(s: Shared, to: Place, by: ts.Node): string {
        const { from } = s, [into, of] = [to, from].map(p => p.texts[p.texts.length - 1]!) as [string, string];
        const file = by.getSourceFile(), line = `${file.fileName.replace(/^.*[\\/]/, "")}:${file.getLineAndCharacterOfPosition(by.getStart(file)).line + 1}`;
        const code = s.said.getText();
        if (s.path[s.path.length - 1] === "[]") {
            const struct = this.elementOf(s.said), name = struct?.said ?? "object";
            const why = `${into} gets a copy of each ${name} in ${of} here, where TypeScript has the same ones in both, and ${line} changes one. `;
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

    /** The struct that a list or a Map, which `e` is or copies, has. */
    private elementOf(e: ts.Expression): SimStruct | undefined {
        const of = ts.isNewExpression(e) ? e.arguments?.[0] : e, type = of && this.typeOf(of);
        const held = type && (this.checker.getTypeArguments(type as ts.TypeReference) ?? []);
        return held?.length ? this.classes.structOfType(held[held.length - 1]!) : undefined;
    }

    private typeOf(e: ts.Expression): ts.Type {
        return this.checker.getNonNullableType(this.checker.getTypeAtLocation(e));
    }

    private isObject(type: ts.Type): boolean {
        type = this.checker.getNonNullableType(type);
        return this.checker.isArrayType(type) || ["Map", "Set", "ReadonlyMap", "ReadonlySet"].includes(type.getSymbol()?.getName() ?? "") || !!this.classes.structOfType(type);
    }
}

/** What `list` shares, seen from one step into it: `list.name`, or one of its elements. `text`: the code of that, where it says which. */
function inner(list: readonly Shared[], name: string, text?: string): Shared[] {
    return list.flatMap((s): Shared[] => s.path.length === 0 ? [{ ...s, from: step(s.from, name, text) }] : s.path[0] === name ? [{ ...s, path: s.path.slice(1) }] : []);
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
function isKept(type: PType): boolean {
    return type.k === "struct" || type.k === "list" || type.k === "map" || type.k === "set";
}

/** A new struct like `from`, with nothing of it in common. */
function copyOf(struct: SimStruct, from: string, within: readonly SimStruct[] = []): string {
    if (struct.plain) return `new ${struct.family?.kinds[0]?.cls.name ?? struct.said}(...)`;
    if (within.includes(struct) || !struct.fields.some(f => isKept(f.type))) return `{ ...${from} }`;
    return `{ ${struct.fields.map(f => `${f.name}: ${copyOfPart(f.type, `${from}.${f.name}`, [...within, struct])}`).join(", ")} }`;
}

function copyOfPart(type: PType, of: string, within: readonly SimStruct[]): string {
    if (type.k === "struct") return copyOf(type.of, of, within);
    if (type.k === "map" || type.k === "set") return `new ${type.k === "map" ? "Map" : "Set"}(${of})`;
    if (type.k !== "list") return of;
    const each = "cdefg"[within.length] ?? "x", copy = type.of.k === "struct" ? copyOf(type.of.of, each, within) : "";
    return copy ? `${of}.map(${each} => ${copy.startsWith("{") ? `(${copy})` : copy})` : `[...${of}]`;
}

function isLocal(place: Place): boolean {
    return !!(place.name.flags & ts.SymbolFlags.Variable);
}

/** Where a variable is: what declares it, and all that can name it. */
function rootOf(name: ts.Symbol): ts.Node {
    let at: ts.Node = name.valueDeclaration!.parent;
    while (!ts.isBlock(at) && !ts.isCaseBlock(at) && !ts.isIterationStatement(at, false) && !ts.isFunctionLike(at) && at.parent) at = at.parent;
    return at;
}

function blockOf(node: ts.Node): ts.Node {
    while (!ts.isBlock(node) && !ts.isCaseBlock(node) && !ts.isFunctionLike(node) && node.parent) node = node.parent;
    return node;
}

function bare(node: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)
        || ts.isAwaitExpression(node)) node = node.expression;
    return node;
}

/** An expression's code, the same for each way to write one place. */
function written(e: ts.Expression): string {
    return bare(e).getText().replace(/\s+|!(?!=)/g, "");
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

/** The next statement sure to run after `from` that gives one of `texts` another whole, where none before it, nor `from`'s own (`itself`), is one that `stops`. */
function nextGiven(texts: readonly string[], from: ts.Node, stops: (n: ts.Node) => boolean, itself: boolean): { readonly by: ts.Node; readonly value: ts.Expression | null } | null {
    let at = from;
    while (at.parent && !ts.isBlock(at.parent) && !ts.isCaseOrDefaultClause(at.parent)) {
        if (ts.isFunctionLike(at)) return null;
        at = at.parent;
    }
    if (itself && stops(at)) return null;
    for (; at.parent && !ts.isFunctionLike(at); at = at.parent) {
        const up = at.parent;
        if (ts.isBlock(up) || ts.isCaseOrDefaultClause(up)) {
            for (const next of up.statements.slice(up.statements.indexOf(at as ts.Statement) + 1)) {
                const given = givenBy(next, texts);
                if (given) return given;
                if (jumps(next) || stops(next)) return null;
                texts = texts.filter(text => !counted(next, text));
            }
        } else if (ts.isIterationStatement(up, false)) {
            if (stops(up)) return null;
            texts = texts.filter(text => !/[[(]/.test(text)); // Another turn's this.cells[i] is another
        }
    }
    return null;
}

function givenBy(n: ts.Node, texts: readonly string[]): { readonly by: ts.Node; readonly value: ts.Expression | null } | null {
    if (!ts.isExpressionStatement(n)) return null;
    const e = n.expression;
    if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken) {
        const left = written(e.left);
        return texts.includes(left) ? { by: n, value: e.right } : /^0$/.test(e.right.getText()) && texts.some(text => left === `${text}.length`) ? { by: n, value: null } : null;
    }
    if (!ts.isCallExpression(e) || !ts.isPropertyAccessExpression(e.expression)) return null;
    const on = written(e.expression.expression), [key, value] = e.arguments;
    if (e.expression.name.text === "clear") return texts.includes(on) ? { by: n, value: null } : null;
    return e.expression.name.text === "set" && key && value && texts.includes(`${on}.get(${written(key)})`) ? { by: n, value } : null;
}

/** Whether `n` gives a variable that `text` finds an element by another value. */
function counted(n: ts.Node, text: string): boolean {
    if (!/[[(]/.test(text)) return false;
    const place = ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment ? n.left
        : ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n) ? n.operand : null;
    return place !== null && text.slice(text.search(/[[(]/)).includes(written(place)) || !!ts.forEachChild(n, c => counted(c, text));
}

function jumps(n: ts.Node): boolean {
    return ts.isReturnStatement(n) || ts.isThrowStatement(n) || ts.isBreakOrContinueStatement(n) || !ts.isFunctionLike(n) && !!ts.forEachChild(n, jumps);
}

const OPPOSITES: ReadonlyMap<ts.SyntaxKind, ts.SyntaxKind> = new Map([
    [ts.SyntaxKind.LessThanToken, ts.SyntaxKind.GreaterThanEqualsToken], [ts.SyntaxKind.GreaterThanToken, ts.SyntaxKind.LessThanEqualsToken],
    [ts.SyntaxKind.EqualsEqualsEqualsToken, ts.SyntaxKind.ExclamationEqualsEqualsToken],
]);

/** Whether no item passes both of two filters: `c => c.hp > 0` and `c => c.hp <= 0`, `c => c.open` and `c => !c.open`. */
function apart(a: ts.Expression, b: ts.Expression): boolean {
    const [f, g] = [bare(a), bare(b)];
    if (!ts.isArrowFunction(f) || !ts.isArrowFunction(g) || ts.isBlock(f.body) || ts.isBlock(g.body) || f.parameters.length !== 1 || g.parameters.length !== 1) return false;
    const names = [f, g].map(x => x.parameters[0]!.name.getText());
    const text = (e: ts.Expression, i: number) => written(e).replace(new RegExp(`(?<![\\w$.])${names[i]!.replace(/\$/g, "\\$&")}(?![\\w$])`, "g"), "$x");
    const not = (e: ts.Expression) => ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.ExclamationToken ? e.operand : null;
    const [p, q] = [bare(f.body), bare(g.body)], [notP, notQ] = [not(p), not(q)];
    if (notP && text(notP, 0) === text(q, 1) || notQ && text(notQ, 1) === text(p, 0)) return true;
    if (!ts.isBinaryExpression(p) || !ts.isBinaryExpression(q) || text(p.left, 0) !== text(q.left, 1) || text(p.right, 0) !== text(q.right, 1)) return false;
    return OPPOSITES.get(p.operatorToken.kind) === q.operatorToken.kind || OPPOSITES.get(q.operatorToken.kind) === p.operatorToken.kind;
}
