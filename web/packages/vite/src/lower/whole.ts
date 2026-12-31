// Which numbers are whole by what the code says: a literal, a `.length`, `Math.floor(x)`, an `i32`, what's added up of
// those, and a variable or a list that gets nothing else. TypeScript has them all as `number`.

import ts from "@typescript/typescript6";
import { listed } from "./literals.js";
import { returnsOf } from "./sharing.js";

const KEPT: ReadonlySet<ts.SyntaxKind> = new Set([ts.SyntaxKind.EqualsToken, ts.SyntaxKind.PlusEqualsToken, ts.SyntaxKind.MinusEqualsToken, ts.SyntaxKind.AsteriskEqualsToken]);
/** A list's methods that give their function an item and its place. */
const ITEMS: ReadonlySet<string> = new Set(["forEach", "map", "filter", "some", "every", "find", "findIndex", "reduce"]);
const ROUNDS: ReadonlySet<string> = new Set(["floor", "trunc", "round", "ceil"]);
/** Math's that give a whole number of whole ones. */
const KEEPS: ReadonlySet<string> = new Set(["min", "max", "abs", "sign"]);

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

    /** `given`: what every call gives a parameter, `gives`: what a function gives back, and `filled`: what a field gets, where all of it is known. */
    constructor(private readonly checker: ts.TypeChecker, private readonly known: Known = () => undefined,
                private readonly given: (p: ts.ParameterDeclaration) => readonly Given[] | null = () => null,
                private readonly gives: (runs: ts.Node) => readonly ts.Expression[] | null = () => null,
                private readonly filled: (field: ts.Symbol) => Filled | null = () => null) {}

    /** Every write to the variable `name` keeps it whole: ++, --, or =, +=, -=, *= of a whole value. */
    isKept(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        return this.everyUse(name, use => {
            const by = use.parent;
            return !(ts.isBinaryExpression(by) && by.left === use && isAssignment(by.operatorToken.kind)) || KEPT.has(by.operatorToken.kind) && this.number(by.right, symbol);
        });
    }

    /** ...and all that is put in the list `name`: `own[0] = 1`, `own.push(this.level)`. */
    isListKept(name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        return this.everyUse(name, use => {
            const by = use.parent;
            if (ts.isVariableDeclaration(by)) return by.name === name; // (Another name for it, which may put more in it)
            if (ts.isBinaryExpression(by) && by.left === use && isAssignment(by.operatorToken.kind)) return this.list(by.right, symbol);
            if (ts.isPropertyAccessExpression(by) && ts.isCallExpression(by.parent) && by.parent.expression === by) {
                const { text } = by.name, given = by.parent.arguments;
                const put = text === "push" || text === "unshift" ? given : text === "splice" ? given.slice(2) : text === "fill" ? given.slice(0, 1) : [];
                return put.every(e => ts.isSpreadElement(e) ? this.list(e.expression, symbol) : this.number(e, symbol));
            }
            if (!ts.isElementAccessExpression(by) || by.expression !== use) return true;
            const place = around(by), sets = place.parent;
            return !(ts.isBinaryExpression(sets) && sets.left === place && isAssignment(sets.operatorToken.kind)) || KEPT.has(sets.operatorToken.kind) && this.number(sets.right, symbol);
        });
    }

    /** Whether `e` is a whole number by what it says, where `self`, the variable that is asked about, is one. */
    number(e: ts.Expression, self?: ts.Symbol): boolean {
        e = bare(e);
        if (ts.isNumericLiteral(e)) return Number.isInteger(Number(e.text)) && Number(e.text) < 2 ** 31;
        if (ts.isPrefixUnaryExpression(e) && (e.operator === ts.SyntaxKind.MinusToken || e.operator === ts.SyntaxKind.PlusToken)) return this.number(e.operand, self);
        if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.TildeToken) return true;
        if (ts.isBinaryExpression(e)) {
            const op = e.operatorToken.kind;
            return BITS.has(op) || [ts.SyntaxKind.PlusToken, ts.SyntaxKind.MinusToken, ts.SyntaxKind.AsteriskToken, ts.SyntaxKind.PercentToken].includes(op)
                && this.number(e.left, self) && this.number(e.right, self);
        }
        if (ts.isConditionalExpression(e)) return this.number(e.whenTrue, self) && this.number(e.whenFalse, self);
        if (ts.isCallExpression(e)) {
            const on = ts.isPropertyAccessExpression(e.expression) ? e.expression : null;
            if (on && ts.isIdentifier(on.expression) && on.expression.text === "Math" && ROUNDS.has(on.name.text)) return true;
            if (on && ts.isIdentifier(on.expression) && on.expression.text === "Math" && KEEPS.has(on.name.text)) return e.arguments.length > 0 && e.arguments.every(a => ts.isSpreadElement(a) ? this.list(a.expression, self) : this.number(a, self));
            const runs = this.checker.getResolvedSignature(e)?.declaration;
            return !!runs && !ts.isJSDocSignature(runs) && (this.isI32(runs.type) || isSaidWhole(runs.type) || this.isGiven(runs)); // `this.next()`, which says it gives one
        }
        if (ts.isPropertyAccessExpression(e)) {
            // A list's or a text's, and not a field of the game's own by the name
            const of = this.checker.getNonNullableType(this.checker.getTypeAtLocation(e.expression));
            if (e.name.text === "length" && (this.checker.isArrayType(of) || this.checker.isTupleType(of) || (of.flags & ts.TypeFlags.StringLike) !== 0)) return true;
            return this.isField(this.checker.getSymbolAtLocation(e.name), false);
        }
        if (ts.isElementAccessExpression(e)) return this.list(e.expression, self);
        if (!ts.isIdentifier(e)) return false;
        const symbol = this.checker.getSymbolAtLocation(e), known = this.known(e);
        return self !== undefined && symbol === self || (known ? known.whole && !known.list : this.isVariable(symbol, false));
    }

    /** Whether all that the function `runs` gives back is. */
    isGiven(runs: ts.Node): boolean {
        const all = this.gives(runs);
        return !!all && this.found(runs, () => all.every(e => this.number(e)));
    }

    /** ...the field `field`, or each item of it, by its type or by all that it gets. */
    private isField(field: ts.Symbol | undefined, list: boolean): boolean {
        const type = typeOf(field?.valueDeclaration), all = field && this.filled(field);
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
        const all = field && this.filled(field);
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

    /** Whether each item of the list `e` is, as `self`'s are. */
    list(e: ts.Expression, self?: ts.Symbol): boolean {
        e = bare(e);
        if (ts.isArrayLiteralExpression(e)) return e.elements.every(x => ts.isSpreadElement(x) ? this.list(x.expression, self) : this.number(x, self));
        if (ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression)) {
            const made = this.mapped(e);
            return made ? made.length > 0 && made.every(x => this.number(x, self)) : ["filter", "slice", "sort", "toSorted"].includes(e.expression.name.text) && this.list(e.expression.expression, self);
        }
        if (ts.isPropertyAccessExpression(e)) return this.isField(this.checker.getSymbolAtLocation(e.name), true);
        if (!ts.isIdentifier(e)) return false;
        const symbol = this.checker.getSymbolAtLocation(e), known = this.known(e);
        return self !== undefined && symbol === self || (known ? known.whole && known.list : this.isVariable(symbol, true));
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
            return !!from && this.found(symbol, () => (from === "place" ? !list : "escapedName" in from ? this.isField(from, list) : !list && this.list(from)) && (list ? this.isListKept(name) : this.isKept(name)));
        }
        if (isSaidWhole(made.type) || (list ? this.isListOfI32(made.type) : this.isI32(made.type))) return true;
        const given = ts.isParameter(made) && !list ? this.given(made) : null;
        if (ts.isParameter(made) && !given) return !list && this.isItem(made, l => this.list(l));
        if (made.type && !/^(number|f32)(\[\])?$/.test(made.type.getText())) return false;
        const of = made.parent.parent, { name, initializer } = made;
        return this.found(symbol, () => given ? given.every(g => g === "place" || ("itemOf" in g ? this.list(g.itemOf) : this.number(g))) && this.isKept(name) : ts.isForOfStatement(of) ? !list && this.list(of.expression)
            : !!initializer && (list ? this.list(initializer) && this.isListKept(name) : this.number(initializer) && this.isKept(name)));
    }

    /** What the name of `const { n } = this.slot` or `for (const [i, v] of list.entries())` is: a field, one of a list, or a place in one. */
    private takenFrom(e: ts.BindingElement): ts.Symbol | ts.Expression | "place" | null {
        const { parent: pattern } = e, on = pattern.parent;
        if (e.initializer || e.dotDotDotToken) return null;
        if (ts.isObjectBindingPattern(pattern)) {
            const name = e.propertyName ?? e.name;
            return ts.isIdentifier(name) ? this.checker.getNonNullableType(this.checker.getTypeAtLocation(pattern)).getProperty(name.text) ?? null : null;
        }
        if (!ts.isVariableDeclaration(on)) return null;
        if (!ts.isForOfStatement(on.parent.parent)) return on.initializer ?? null; // const [first, second] = list
        const all = bare(on.parent.parent.expression), of = ts.isCallExpression(all) && ts.isPropertyAccessExpression(all.expression) && all.expression.name.text === "entries" ? all.expression.expression : null;
        return !of || !this.checker.isArrayType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(of))) ? null : pattern.elements.indexOf(e) === 0 ? "place" : of;
    }

    /** Whether the whole number `e` is an i32 in the match too, and not an f32 that holds one, as `let sum = 0` is. */
    hasI32(e: ts.Expression): boolean {
        e = bare(e);
        if (ts.isPrefixUnaryExpression(e)) return e.operator === ts.SyntaxKind.TildeToken || this.hasI32(e.operand);
        if (ts.isBinaryExpression(e)) return BITS.has(e.operatorToken.kind) || this.hasI32(e.left) || this.hasI32(e.right);
        if (ts.isConditionalExpression(e)) return this.hasI32(e.whenTrue) || this.hasI32(e.whenFalse);
        if (ts.isCallExpression(e)) {
            const on = ts.isPropertyAccessExpression(e.expression) ? e.expression : null;
            const items = this.mapped(e);
            if (items) return this.anyI32(e.arguments[0]!, items);
            if (on && this.checker.isArrayType(this.checker.getTypeAtLocation(on.expression))) return this.hasI32(on.expression); // this.slots.slice(1)
            if (on && ts.isIdentifier(on.expression) && on.expression.text === "Math") return false;
            const runs = this.checker.getResolvedSignature(e)?.declaration, all = runs && this.gives(runs);
            if (!runs || !all) return !runs || ts.isJSDocSignature(runs) || !isSaidWhole(runs.type);
            return this.anyI32(runs, all);
        }
        if (ts.isArrayLiteralExpression(e)) return e.elements.some(x => this.hasI32(ts.isSpreadElement(x) ? x.expression : x));
        if (ts.isElementAccessExpression(e)) return this.hasI32(e.expression);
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
            return !!from && from !== "place" && ("escapedName" in from ? this.isI32Field(from) : this.anyI32(made, [from]));
        }
        if (!made || !(ts.isVariableDeclaration(made) || ts.isParameter(made))) return false;
        if (made.type) return this.isI32(made.type) || this.isListOfI32(made.type);
        if (ts.isParameter(made)) return this.isItem(made, l => this.hasI32(l));
        const of = made.parent.parent;
        const from = ts.isForOfStatement(of) ? of.expression : made.initializer;
        return !!from && this.anyI32(made, [from]);
    }

    /** Whether `p` is what a list's method gives its function: the place of an item, or an item of a list that `holds`. */
    private isItem(p: ts.ParameterDeclaration, holds: (list: ts.Expression) => boolean): boolean {
        const f = p.parent, call = f.parent;
        if (!ts.isArrowFunction(f) || !ts.isCallExpression(call) || call.arguments[0] !== f || !ts.isPropertyAccessExpression(call.expression)) return false;
        const { name: { text }, expression: list } = call.expression, at = f.parameters.indexOf(p) - (text === "reduce" ? 1 : 0);
        return ITEMS.has(text) && this.checker.isArrayType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(list))) && (at === 1 || at === 0 && holds(list));
    }

    private isI32(type: ts.TypeNode | undefined): boolean {
        if (!type || !ts.isTypeReferenceNode(type) && !ts.isImportTypeNode(type)) return false;
        if (/\bi32$/.test(type.getText())) return true;
        const as = ts.isTypeReferenceNode(type) ? this.checker.getSymbolAtLocation(type.typeName)?.declarations?.[0] : undefined;
        return !!as && ts.isTypeAliasDeclaration(as) && this.isI32(as.type); // type Seed = i32
    }

    private isListOfI32(type: ts.TypeNode | undefined): boolean {
        return !!type && this.isI32(listed(type));
    }

    private everyUse(name: ts.Identifier, holds: (use: ts.Expression) => boolean): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        const visit = (n: ts.Node): boolean => (!ts.isIdentifier(n) || n === name || this.checker.getSymbolAtLocation(n) !== symbol || holds(around(n))) && !ts.forEachChild(n, c => !visit(c));
        return visit(blockOf(name));
    }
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
