// Which numbers are whole by what the code says: a literal, a `.length`, `Math.floor(x)`, an `i32`, what's added up of
// those, and a variable or a list that gets nothing else. TypeScript has them all as `number`.

import ts from "@typescript/typescript6";
import { listed } from "./literals.js";
import { returnsOf } from "./sharing.js";
import { countOf } from "./loops.js";
import { THREE_MATHS, threeMath } from "./three-math.js";

const KEPT: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.EqualsToken, ts.SyntaxKind.PlusEqualsToken, ts.SyntaxKind.MinusEqualsToken, ts.SyntaxKind.AsteriskEqualsToken]);
/** A list's methods that give their function an item and its place. */
const ITEMS: ReadonlySet<string> = new Set(["forEach", "map", "filter", "some", "every", "find", "findIndex", "reduce"]);
const ROUNDS: ReadonlySet<string> = new Set(["floor", "trunc", "round", "ceil"]);
/** Math's that give a whole number of whole ones. */
const KEEPS: ReadonlySet<string> = new Set(["min", "max", "abs", "sign"]);

/** A list's or a text's methods that give a place in it, and a list's that give how long it is. */
const PLACES: ReadonlySet<string> = new Set(["indexOf", "lastIndexOf", "findIndex", "findLastIndex"]);
const LENGTHS: ReadonlySet<string> = new Set(["push", "unshift"]);
/** A list's that give one of what it has, or none. */
const ONES: ReadonlySet<string> = new Set(["find", "findLast", "at", "pop", "shift"]);
/** One of two values. */
const EITHER: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.QuestionQuestionToken, ts.SyntaxKind.BarBarToken, ts.SyntaxKind.AmpersandAmpersandToken]);

/** JavaScript's own on whole numbers of 32 bits, whatever they're given. */
const BITS: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.AmpersandToken, ts.SyntaxKind.BarToken, ts.SyntaxKind.CaretToken, ts.SyntaxKind.LessThanLessThanToken, ts.SyntaxKind.GreaterThanGreaterThanToken]);

/** After a number's type: it's whole, so an i32's place takes it. */
export const WHOLE = "/*purr:whole*/";

/** Whether `type`, a number's, was said to be whole. */
export function isSaidWhole(type: ts.TypeNode | undefined): boolean {
    return !!type && type.getSourceFile().text.startsWith(WHOLE, type.end);
}

/** What a parameter gets: a value, an item of a list, or an item's place in one. */
export type Given = ts.Expression | { readonly itemOf: ts.Expression } | "place";

/** All that a field gets: a value, or the variable or the field that it's taken from. */
export type Filled = readonly (ts.Expression | ts.Symbol)[];

/** What the one that asks knows of a variable: undefined for one it has not seen. */
type Known = (name: ts.Identifier) => { readonly whole: boolean; readonly list: boolean } | undefined;

export class Whole {
    private readonly laters = new Map<ts.Symbol | ts.Node | Filled, boolean>();
    private readonly i32s = new Map<ts.Node | Filled, boolean>();
    /** The functions and variables that `hasI32` has asked about for one of them. */
    private readonly asking = new Set<ts.Node | Filled>();

    /** `given`: what every call gives a parameter, `gives`: what a function gives back, and `filled`: what a field gets, where all of it is known. `says`: the type that a function says it gives. */
    constructor(private readonly checker: ts.TypeChecker, private readonly known: Known = () => undefined,
                private readonly given: (p: ts.ParameterDeclaration) => readonly Given[] | null = () => null,
                private readonly gives: (runs: ts.Node) => readonly ts.Expression[] | null = () => null,
                private readonly filled: (field: ts.Symbol) => Filled | null = () => null,
                private readonly says: (runs: ts.SignatureDeclaration) => ts.TypeNode | undefined = runs => runs.type) {}

    /** Every write to the variable `name` keeps it whole: ++, --, or =, +=, -=, *= of a whole value. */
    isKept(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        return this.everyUse(name, use => {
            const by = use.parent;
            return !(ts.isBinaryExpression(by) && by.left === use && isAssignment(by.operatorToken.kind)) || KEPT.has(by.operatorToken.kind) && this.number(by.right, symbol);
        });
    }

    /** ...and all that is put in the list `name`, or in one that it has: `own[0] = 1`, `own.push(this.level)`, `rows[y]![x] = 1`. */
    isListKept(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        return this.everyUse(name, use => {
            for (let at = use; ;) {
                const by = at.parent, isList = (): boolean => at === use || this.isList(at);
                if (ts.isVariableDeclaration(by)) return at === use ? by.name === name : !isList() || (ts.isIdentifier(by.name) ? this.isListKept(by.name) : !by.name.elements.some(e => ts.isBindingElement(e) && this.isList(e.name))); // (Another name for it, which may put more in it)
                if (ts.isForOfStatement(by) && by.expression === at) return !ts.isVariableDeclarationList(by.initializer) || by.initializer.declarations.every(d => !this.isList(d.name) || ts.isIdentifier(d.name) && this.isListKept(d.name));
                if (ts.isBinaryExpression(by) && by.left === at && isAssignment(by.operatorToken.kind)) return isList() ? this.list(by.right, symbol) : KEPT.has(by.operatorToken.kind) && this.number(by.right, symbol);
                if (ts.isPropertyAccessExpression(by) && ts.isCallExpression(by.parent) && by.parent.expression === by) {
                    const { text } = by.name, given = by.parent.arguments;
                    if (ONES.has(text) && text !== "pop" && text !== "shift" && this.isList(by.parent)) { // rows.at(-1)![0] = 0.5
                        at = around(by.parent);
                        continue;
                    }
                    const put = text === "push" || text === "unshift" ? given : text === "splice" ? given.slice(2) : text === "fill" ? given.slice(0, 1) : [];
                    return put.every(e => ts.isSpreadElement(e) ? this.list(e.expression, symbol) : this.item(e, symbol));
                }
                if (!ts.isElementAccessExpression(by) || by.expression !== at) return true;
                at = around(by);
            }
        });
    }

    private isList(e: ts.Node): boolean {
        return this.isListType(this.checker.getTypeAtLocation(e));
    }

    /** ...one of a fixed length too: `[[1, 0], [0, 1]] as const`. */
    private isListType(type: ts.Type): boolean {
        type = this.checker.getNonNullableType(type);
        return (type.isUnion() ? type.types : [type]).every(t => this.checker.isArrayType(t) || this.checker.isTupleType(t));
    }

    /** Whether `e`, an item of a list, is a whole number, or a list of those. */
    private item(e: ts.Expression, self?: ts.Symbol): boolean {
        return !ts.isNumericLiteral(e) && this.isList(e) ? this.list(e, self) : this.number(e, self);
    }

    /** Whether `e` is a whole number by what it says, where it's there at all. `self`, the variable that is asked about, is one. */
    number(e: ts.Expression, self?: ts.Symbol): boolean {
        e = bare(e);
        if (ts.isNumericLiteral(e)) return Number.isInteger(Number(e.text)) && Number(e.text) < 2 ** 31;
        if (ts.isPrefixUnaryExpression(e) && (e.operator === ts.SyntaxKind.MinusToken || e.operator === ts.SyntaxKind.PlusToken)) return this.number(e.operand, self);
        if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.TildeToken) return true;
        if (ts.isPostfixUnaryExpression(e) || ts.isPrefixUnaryExpression(e) && e.operator !== ts.SyntaxKind.ExclamationToken) return this.number(e.operand, self); // this.n++
        if (ts.isBinaryExpression(e)) {
            const op = e.operatorToken.kind;
            if (op === ts.SyntaxKind.EqualsToken) return this.number(e.right, self);
            if (KEPT.has(op)) return this.number(e.left, self) && this.number(e.right, self); // this.n += 2
            return BITS.has(op) || [...EITHER, ts.SyntaxKind.PlusToken, ts.SyntaxKind.MinusToken, ts.SyntaxKind.AsteriskToken, ts.SyntaxKind.PercentToken].includes(op)
                && this.number(e.left, self) && this.number(e.right, self);
        }
        if (ts.isConditionalExpression(e)) return this.number(e.whenTrue, self) && this.number(e.whenFalse, self);
        if (ts.isAwaitExpression(e)) return this.number(e.expression, self);
        if (ts.isCallExpression(e)) {
            const on = ts.isPropertyAccessExpression(e.expression) ? e.expression : null;
            if (on && ts.isIdentifier(on.expression) && on.expression.text === "Math" && ROUNDS.has(on.name.text)) return true;
            if (on && ts.isIdentifier(on.expression) && on.expression.text === "Math" && KEEPS.has(on.name.text)) return e.arguments.length > 0 && e.arguments.every(a => ts.isSpreadElement(a) ? this.list(a.expression, self) : this.number(a, self));
            const three = THREE_MATHS.get(threeMath(this.checker, e.expression) ?? "");
            if (three) return !!three.keeps && e.arguments.every(a => this.number(a, self));
            const kind = on && this.kindOf(on.expression), runs = this.checker.getResolvedSignature(e)?.declaration;
            if (kind) {
                const { text } = on.name, sum = kind === "list" && text === "reduce" ? this.sum(e) : null;
                if (sum) return sum.every(x => this.number(x, self)) && (e.arguments.length > 1 || this.list(on.expression, self));
                return kind !== "map" && PLACES.has(text) || kind === "text" && text === "charCodeAt" || kind === "list" && (LENGTHS.has(text) || ONES.has(text) && this.list(on.expression, self))
                    || kind === "map" && text === "get" && this.isI32(this.heldNode(on.expression, 1));
            }
            return !!runs && !ts.isJSDocSignature(runs) && (this.isI32(this.says(runs)) || isSaidWhole(runs.type) || this.isGiven(runs)); // `this.next()`, which says it gives one
        }
        if (ts.isPropertyAccessExpression(e)) {
            // A list's or a text's, and not a field of the game's own by the name
            const kind = this.kindOf(e.expression);
            if (kind && e.name.text === (kind === "map" ? "size" : "length")) return true;
            return this.isField(this.checker.getSymbolAtLocation(e.name), false);
        }
        if (ts.isElementAccessExpression(e)) return this.list(e.expression, self);
        if (!ts.isIdentifier(e)) return false;
        const symbol = this.checker.getSymbolAtLocation(e), known = this.known(e);
        return self !== undefined && symbol === self || (known ? known.whole && !known.list : this.isVariable(symbol, false));
    }

    /** What of JavaScript's own `e` is: a list, a text, or a Map or a Set. */
    private kindOf(e: ts.Expression): "list" | "text" | "map" | null {
        const of = this.checker.getNonNullableType(this.checker.getTypeAtLocation(e));
        return this.isListType(of) ? "list" : of.flags & ts.TypeFlags.StringLike ? "text" : /^(?:Readonly)?(?:Map|Set)$/.test(of.getSymbol()?.getName() ?? "") ? "map" : null;
    }

    /** All that `list.reduce((a, b) => a + b, 0)` may be, where the function is written there: what it starts as, and what each turn gives. */
    private sum(e: ts.CallExpression): readonly ts.Expression[] | null {
        const f = e.arguments[0] && bare(e.arguments[0]);
        return f && ts.isArrowFunction(f) ? [...e.arguments.slice(1, 2), ...returnsOf(f)] : null;
    }

    /** The type that the code says of the keys (0) and the values (1) of the Map `e`, or of what the Set `e` has. */
    private heldNode(e: ts.Expression, at: 0 | 1): ts.TypeNode | undefined {
        e = bare(e);
        const made = ts.isIdentifier(e) || ts.isPropertyAccessExpression(e) ? this.checker.getSymbolAtLocation(ts.isIdentifier(e) ? e : e.name)?.valueDeclaration : undefined;
        const type = typeOf(made), start = made && (ts.isVariableDeclaration(made) || ts.isPropertyDeclaration(made)) && made.initializer ? bare(made.initializer) : undefined;
        return type ? ts.isTypeReferenceNode(type) ? type.typeArguments?.[at] : undefined : start && ts.isNewExpression(start) ? start.typeArguments?.[at] : undefined;
    }

    /** Whether all that the function `runs` gives back is, or each item of the lists that it does. */
    isGiven(runs: ts.Node, list = false): boolean {
        const all = this.gives(runs), signature = all && this.checker.getSignatureFromDeclaration(runs as ts.SignatureDeclaration);
        if (!all || !signature || this.isListType(signature.getReturnType()) !== list) return false;
        return this.found(all, () => all.every(e => isNone(e) || (list ? this.list(e) : this.number(e))));
    }

    /** ...the field `field`, or each item of it, by its type or by all that it gets. */
    private isField(field: ts.Symbol | undefined, list: boolean): boolean {
        const made = field?.valueDeclaration, type = typeOf(made), all = field && this.filled(field);
        if (made && ts.isGetAccessor(made) && !type) return list ? this.givesList(made) : this.isI32(this.says(made)) || this.isGiven(made);
        return isSaidWhole(type) || (list ? this.isListOfI32(type) : this.isI32(type)) || !!all && this.found(all, () => all.every(v => this.fills(v, list)));
    }

    /** ...what a field gets. */
    fills(value: ts.Expression | ts.Symbol, list: boolean): boolean {
        return !("escapedName" in value) ? list ? this.list(value) : this.number(value) : value.flags & ts.SymbolFlags.Property ? this.isField(value, list) : this.isVariable(value, list);
    }

    /** ...and is an i32 in the match. */
    fillsI32(value: ts.Expression | ts.Symbol): boolean {
        return !("escapedName" in value) ? this.hasI32(value) : value.flags & ts.SymbolFlags.Property ? this.isI32Field(value) : this.isI32Variable(value);
    }

    private isI32Field(field: ts.Symbol | undefined): boolean {
        const made = field?.valueDeclaration, all = field && this.filled(field), gives = made && ts.isGetAccessor(made) && !made.type ? this.gives(made) : null;
        if (gives) return this.anyI32(gives, gives);
        return all ? this.anyI32(all, all) : !isSaidWhole(typeOf(field?.valueDeclaration));
    }

    /** What `find` says of `of`, which is whole while it looks: one whose own writes read it is whole where all else is. */
    private found(of: ts.Symbol | ts.Node | Filled, find: () => boolean): boolean {
        const known = this.laters.get(of);
        if (known !== undefined) return known;
        const before = new Set(this.laters.keys());
        this.laters.set(of, true);
        const whole = find();
        // (And what was found whole because this one was isn't, where it's not)
        if (!whole) for (const other of [...this.laters.keys()]) if (!before.has(other)) this.laters.delete(other);
        this.laters.set(of, whole);
        return whole;
    }

    /** Whether what a loop over the Set `e`, or the keys or the values of a Map, has is an i32. Undefined for any other `e`. */
    private heldIn(e: ts.Expression): boolean | undefined {
        const on = ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && ["keys", "values"].includes(e.expression.name.text) ? e.expression : null;
        if (on && this.kindOf(on.expression) === "map") return this.isI32(this.heldNode(on.expression, on.name.text === "values" && this.heldNode(on.expression, 1) ? 1 : 0));
        return !on && this.kindOf(e) === "map" ? this.isI32(this.heldNode(e, 0)) : undefined;
    }

    /** Whether each item of the list `e` is, as `self`'s are. Of a list of lists: all that is in those. */
    list(e: ts.Expression, self?: ts.Symbol): boolean {
        e = bare(e);
        const held = this.heldIn(e);
        if (held !== undefined) return held;
        if (ts.isArrayLiteralExpression(e)) return e.elements.every(x => ts.isSpreadElement(x) ? !!countOf(x.expression) || this.list(x.expression, self) : this.item(x, self));
        if (ts.isElementAccessExpression(e)) { // rows[y]
            let of = bare(e.expression);
            while (ts.isElementAccessExpression(of)) of = bare(of.expression);
            // (A field with no type of its own may get more in one of its lists than it's asked of)
            return ts.isPropertyAccessExpression(of) ? this.isListOfI32(typeOf(this.checker.getSymbolAtLocation(of.name)?.valueDeclaration)) : this.list(of, self);
        }
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)) {
            const made = this.mapped(e), runs = made ? undefined : this.checker.getResolvedSignature(e)?.declaration;
            if (runs && !ts.isJSDocSignature(runs) && !runs.getSourceFile().isDeclarationFile) return this.givesList(runs);
            return made ? made.length > 0 && made.every(x => this.item(x, self)) : (ONES.has(e.expression.name.text) || ["filter", "slice", "sort", "toSorted", "reverse", "toReversed", "flat"].includes(e.expression.name.text)) && this.list(e.expression.expression, self);
        }
        if (ts.isCallExpression(e)) {
            const runs = this.checker.getResolvedSignature(e)?.declaration;
            return !!runs && !ts.isJSDocSignature(runs) && this.givesList(runs);
        }
        if (ts.isPropertyAccessExpression(e)) return this.isField(this.checker.getSymbolAtLocation(e.name), true);
        if (!ts.isIdentifier(e)) return false;
        const symbol = this.checker.getSymbolAtLocation(e), known = this.known(e);
        return self !== undefined && symbol === self || (known ? known.whole && known.list : this.isVariable(symbol, true));
    }

    private givesList(runs: ts.SignatureDeclaration): boolean {
        return isSaidWhole(runs.type) || this.isListOfI32(this.says(runs)) || !runs.type && this.isGiven(runs, true);
    }

    /** ...the variable or the parameter `symbol`, or each item of it, by where it's made and what it's given. */
    isVariable(symbol: ts.Symbol | undefined, list: boolean): boolean {
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const made = symbol?.valueDeclaration;
        if (!symbol || !made || !(ts.isVariableDeclaration(made) || ts.isParameter(made) || ts.isBindingElement(made)) || !ts.isIdentifier(made.name)) return false;
        const known = this.laters.get(symbol);
        if (known !== undefined) return known;
        if (ts.isBindingElement(made)) {
            const from = this.takenFrom(made), { name } = made;
            if (from && from !== "place" && !("escapedName" in from) && ts.isTypeNode(from)) return !list && this.isI32(from) && this.isKept(name);
            return !!from && this.found(symbol, () => (from === "place" ? !list : "escapedName" in from ? this.isField(from, list) : this.list(from)) && (list ? this.isListKept(name) : this.isKept(name)));
        }
        if (isSaidWhole(made.type) || (list ? this.isListOfI32(made.type) : this.isI32(made.type))) return true;
        const given = ts.isParameter(made) && !list ? this.given(made) : null;
        if (ts.isParameter(made) && !given) return this.isItem(made, l => this.list(l)) || !list && this.isSum(made, symbol);
        if (made.type && !this.isNumbers(made.type)) return false;
        const of = made.parent.parent, { name, initializer } = made;
        return this.found(symbol, () => given ? given.every(g => g === "place" || ("itemOf" in g ? this.list(g.itemOf) : this.number(g))) && this.isKept(name) : ts.isForOfStatement(of) ? this.list(of.expression) && (!list || this.isListKept(name))
            : !!initializer && (list ? this.list(initializer) && this.isListKept(name) : this.number(initializer) && this.isKept(name)));
    }

    /** What the name of `const { n } = this.slot` or `for (const [i, v] of list.entries())` is: a field, one of a list, a place in one, or of the type that a Map has. */
    private takenFrom(e: ts.BindingElement): ts.Symbol | ts.Expression | ts.TypeNode | "place" | null {
        const { parent: pattern } = e, on = pattern.parent;
        if (e.initializer || e.dotDotDotToken) return null;
        if (ts.isObjectBindingPattern(pattern)) {
            const name = e.propertyName ?? e.name;
            return ts.isIdentifier(name) ? this.checker.getNonNullableType(this.checker.getTypeAtLocation(pattern)).getProperty(name.text) ?? null : null;
        }
        if (!ts.isVariableDeclaration(on)) return null;
        if (!ts.isForOfStatement(on.parent.parent)) return on.initializer ?? null; // const [first, second] = list
        const all = bare(on.parent.parent.expression), of = ts.isCallExpression(all) && ts.isPropertyAccessExpression(all.expression) && all.expression.name.text === "entries" ? all.expression.expression : null;
        if (this.kindOf(of ?? all) === "map") return this.heldNode(of ?? all, pattern.elements.indexOf(e) === 1 && this.heldNode(of ?? all, 1) ? 1 : 0) ?? null; // for (const [name, left] of this.left)
        return !of || !this.isList(of) ? null : pattern.elements.indexOf(e) === 0 ? "place" : of;
    }

    /** Whether the whole number `e` is an i32 in the match too, and not an f32 that holds one, as `let sum = 0` is. */
    hasI32(e: ts.Expression): boolean {
        e = bare(e);
        if (ts.isPrefixUnaryExpression(e)) return e.operator === ts.SyntaxKind.TildeToken || this.hasI32(e.operand);
        if (ts.isPostfixUnaryExpression(e)) return this.hasI32(e.operand);
        if (ts.isBinaryExpression(e) && KEPT.has(e.operatorToken.kind)) return this.hasI32(e.left);
        if (ts.isBinaryExpression(e)) return BITS.has(e.operatorToken.kind) || this.hasI32(e.left) || this.hasI32(e.right);
        if (ts.isConditionalExpression(e)) return this.hasI32(e.whenTrue) || this.hasI32(e.whenFalse);
        if (ts.isCallExpression(e)) {
            const on = ts.isPropertyAccessExpression(e.expression) ? e.expression : null;
            const items = this.mapped(e);
            if (items) return this.anyI32(e.arguments[0]!, items);
            const kind = on && this.kindOf(on.expression), sum = kind === "list" && on!.name.text === "reduce" ? this.sum(e) : null;
            if (sum) return this.anyI32(e, sum) || e.arguments.length < 2 && this.hasI32(on!.expression);
            if (kind === "map") return on!.name.text !== "has";
            if (kind === "text" || kind === "list" && (PLACES.has(on!.name.text) || LENGTHS.has(on!.name.text))) return true;
            if (on && this.isList(on.expression)) return this.hasI32(on.expression); // this.slots.slice(1)
            if (on && ts.isIdentifier(on.expression) && on.expression.text === "Math") return false;
            const runs = this.checker.getResolvedSignature(e)?.declaration, all = runs && this.gives(runs);
            if (!runs || !all) return !runs || ts.isJSDocSignature(runs) || !isSaidWhole(runs.type);
            return this.anyI32(all, all);
        }
        if (ts.isArrayLiteralExpression(e)) return e.elements.some(x => this.hasI32(ts.isSpreadElement(x) ? x.expression : x));
        if (ts.isElementAccessExpression(e)) return this.hasI32(e.expression);
        if (this.kindOf(e) === "map") return true; // (A Set: what is whole in one is an i32)
        if (ts.isPropertyAccessExpression(e) && this.kindOf(e.expression)) return true; // names.length
        return ts.isPropertyAccessExpression(e) ? this.isI32Field(this.checker.getSymbolAtLocation(e.name)) : ts.isIdentifier(e) && this.isI32Variable(this.checker.getSymbolAtLocation(e));
    }

    /** Whether any of `all`, which the function or the variable `runs` gives, is one. Asked once: one that isn't is asked no more for another that asks it. */
    private anyI32(runs: ts.Node | Filled, all: Filled): boolean {
        const known = this.i32s.get(runs);
        if (known !== undefined || this.asking.has(runs)) return known ?? false;
        const first = !this.asking.size;
        this.asking.add(runs);
        const has = all.some(x => this.fillsI32(x));
        if (has) this.i32s.set(runs, true);
        if (!first) return has;
        // (Where the first isn't, none that it asked is: what gives an i32 makes one of all that give what it gives)
        if (!has) for (const asked of this.asking) this.i32s.set(asked, false);
        this.asking.clear();
        return has;
    }

    /** What each item of `list.map(...)` is, where `e` is that: all that its function gives. */
    private mapped(e: ts.CallExpression): readonly ts.Expression[] | null {
        if (!ts.isPropertyAccessExpression(e.expression) || e.expression.name.text !== "map" || !e.arguments[0]) return null;
        const f = bare(e.arguments[0]);
        if (ts.isArrowFunction(f)) return returnsOf(f);
        const made = ts.isIdentifier(f) ? this.checker.getSymbolAtLocation(f)?.valueDeclaration : undefined;
        return made ? this.gives(ts.isVariableDeclaration(made) && made.initializer ? bare(made.initializer) : made) : null;
    }

    isI32Variable(symbol: ts.Symbol | undefined): boolean {
        const made = symbol?.valueDeclaration;
        if (made && ts.isBindingElement(made)) {
            const from = this.takenFrom(made);
            return !!from && from !== "place" && ("escapedName" in from ? this.isI32Field(from) : ts.isTypeNode(from) ? this.isI32(from) : this.anyI32(made, [from]));
        }
        if (!made || !(ts.isVariableDeclaration(made) || ts.isParameter(made))) return false;
        if (made.type) return this.isI32(made.type) || this.isListOfI32(made.type);
        if (ts.isParameter(made)) return this.isItem(made, l => this.hasI32(l));
        const of = made.parent.parent;
        const from = ts.isForOfStatement(of) ? of.expression : made.initializer;
        return !!from && this.anyI32(made, [from]);
    }

    /** Whether `p` is what `reduce` gives its function of all before, and that is whole. */
    private isSum(p: ts.ParameterDeclaration, symbol: ts.Symbol): boolean {
        const f = p.parent, call = f.parent, of = ts.isArrowFunction(f) && f.parameters[0] === p && ts.isCallExpression(call) && ts.isPropertyAccessExpression(call.expression)
            && call.expression.name.text === "reduce" && this.kindOf(call.expression.expression) === "list" ? this.sum(call) : null;
        return !!of && this.found(symbol, () => of.every(e => this.number(e, symbol)) && ((call as ts.CallExpression).arguments.length > 1 || this.list(((call as ts.CallExpression).expression as ts.PropertyAccessExpression).expression))
            && this.isKept(p.name as ts.Identifier));
    }

    /** Whether `p` is what a list's method gives its function: the place of an item, or an item of a list that `holds`. */
    private isItem(p: ts.ParameterDeclaration, holds: (list: ts.Expression) => boolean): boolean {
        const f = p.parent, call = f.parent;
        if (!ts.isArrowFunction(f) || !ts.isCallExpression(call) || call.arguments[0] !== f || !ts.isPropertyAccessExpression(call.expression)) return false;
        const { name: { text }, expression: list } = call.expression, at = f.parameters.indexOf(p) - (text === "reduce" ? 1 : 0);
        return ITEMS.has(text) && this.isList(list) && (at === 1 || at === 0 && holds(list));
    }

    private isI32(type: ts.TypeNode | undefined): boolean {
        if (!type || !ts.isTypeReferenceNode(type) && !ts.isImportTypeNode(type)) return false;
        if (/\bi32$/.test(type.getText())) return true;
        const as = ts.isTypeReferenceNode(type) ? this.checker.getSymbolAtLocation(type.typeName)?.declarations?.[0] : undefined;
        return !!as && ts.isTypeAliasDeclaration(as) && this.isI32(as.type); // type Seed = i32
    }

    private isListOfI32(type: ts.TypeNode | undefined): boolean {
        const of = type && itemsIn(type);
        return !!of?.length && of.every(t => this.isI32(t) || this.isListOfI32(t));
    }

    /** Whether `type` says a number, or a list of them, and not which ones. */
    private isNumbers(type: ts.TypeNode): boolean {
        const of = itemsIn(type);
        return of ? of.every(t => this.isNumbers(t)) : type.kind === ts.SyntaxKind.NumberKeyword || ts.isTypeReferenceNode(type) && type.getText() === "f32";
    }

    private everyUse(name: ts.Identifier, holds: (use: ts.Expression) => boolean): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        const visit = (n: ts.Node): boolean => (!ts.isIdentifier(n) || n === name || this.checker.getSymbolAtLocation(n) !== symbol || holds(around(n))) && !ts.forEachChild(n, c => !visit(c));
        return visit(blockOf(name));
    }
}

/** What a list of `type` has in it: one type, or one for each of `[i32, i32]`. */
function itemsIn(type: ts.TypeNode): readonly ts.TypeNode[] | null {
    const of = listed(type);
    if (of) return [of];
    while (ts.isParenthesizedTypeNode(type) || ts.isTypeOperatorNode(type) && type.operator === ts.SyntaxKind.ReadonlyKeyword) type = type.type;
    return ts.isTupleTypeNode(type) ? type.elements.map(t => ts.isNamedTupleMember(t) ? t.type : t) : null;
}

/** `null` or `undefined`, which a value may be instead. */
function isNone(e: ts.Expression): boolean {
    e = bare(e);
    return e.kind === ts.SyntaxKind.NullKeyword || ts.isIdentifier(e) && e.text === "undefined";
}

/** What a field, a getter, a parameter or a variable says it is. */
function typeOf(made: ts.Declaration | undefined): ts.TypeNode | undefined {
    return made && (ts.isPropertyDeclaration(made) || ts.isGetAccessor(made) || ts.isPropertySignature(made) || ts.isParameter(made) || ts.isVariableDeclaration(made)) ? made.type : undefined;
}

/** `e` with the brackets and the `!`s around it. */
function around(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent)) e = e.parent;
    return e;
}

/** ...without those that it has, and without what says a type of it. */
function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    return e;
}

/** All the code that can use the variable that `name` declares: the block it's in, or its file. */
function blockOf(name: ts.Node): ts.Node {
    let at = name.parent;
    while (!ts.isBlock(at) && !ts.isCaseBlock(at) && !ts.isFunctionLike(at) && !ts.isSourceFile(at) && !ts.isIterationStatement(at, false)) at = at.parent;
    return at;
}

function isAssignment(kind: ts.SyntaxKind): boolean {
    return kind >= ts.SyntaxKind.FirstAssignment && kind <= ts.SyntaxKind.LastAssignment;
}
