/**
 * Forms that say what another does, which the match has already: `do { ... } while (left > 0);`, `Boolean(this.hp)`,
 * `Number(this.isOn)`, `this.bag.concat(more)`, `this.bag.at(-1)`, `Array.from(this.bag)`, and what goes over the names of a constant object:
 * `for (const kind in STATS)`, `kind in STATS`, `Object.values(STATS)`. What each is read as is written here (rewritten.ts).
 */
import ts from "@typescript/typescript6";
import { isAll } from "./literals.js";
import { isArrayOf, loopNamed } from "./loops.js";
import { isAssignment } from "./lost.js";
import type { GivenAs } from "./given-as.js";
import { isOutside } from "./modules.js";
import { callsThreeMath } from "./three-math.js";

/** What stands for a name of its own in a form's text. */
export const NAME = "\u0001";

/** How `[...items, ...more]` begins that was `items.concat(more)`, which reads both once all it's given is worked out. */
const JOINED = "/*concat*/";

/** Before the place in a list that was given to `at`. */
const AT = "/*at*/";

/** What `list.at(i)` was given that the lowering reads as the place `index`, or null. */
export function givenToAt(index: ts.Expression): ts.Expression | null {
    if (!index.getSourceFile().text.slice(index.pos, index.getStart()).endsWith(AT)) return null;
    return ts.isConditionalExpression(index) ? index.whenFalse : index;
}

/** Whether `list` was a `concat`. */
export function isConcat(list: ts.ArrayLiteralExpression): boolean {
    return list.getSourceFile().text.startsWith(JOINED, list.getStart() + 1);
}

/** What a call is read as: text, and the arguments between, each by its place in the call. */
export type Form = readonly (string | ts.Expression | ts.Block)[];

export class Forms {
    /** `stays`: whether an expression is the same each time it's worked out, where nothing runs in between. `isLine`: whether nobody asks what it gives. */
    constructor(private readonly checker: ts.TypeChecker, private readonly stays: (e: ts.Expression) => boolean, private readonly isLine: (e: ts.Expression) => boolean,
                private readonly given: GivenAs | null = null) {}

    /** What the call `node` is read as, or null. */
    of(node: ts.CallExpression): Form | null {
        const { expression: on, arguments: given } = node, [first] = given;
        if (node.questionDotToken) return null;
        const asked = this.given?.in(node); // dist(this, other) as dist({ x: this.x, y: this.y }, { x: other.x, y: other.y })
        if (asked) return [on, "(", ...given.flatMap((g, i): Form => [i ? ", " : "", ...asked.get(g)?.flatMap((name, n): Form => [`${n ? ", " : "{ "}${name}: `, ...part(g), `.${name}`]) ?? [g], asked.has(g) ? " }" : ""]), ")"];
        if (ts.isPropertyAccessExpression(on) && on.name.text === "unshift" && first && this.isLine(node) && this.isList(on.expression, ts.isOptionalChain(on))) {
            return [on.expression, `${on.questionDotToken ? "?" : ""}.splice(0, 0, `, ...given.flatMap((g, i) => i ? [", ", g] : [g]), ")"];
        }
        if (given.some(ts.isSpreadElement)) return null;
        if (ts.isIdentifier(on) && first && given.length === 1 && this.isOwn(on)) {
            if (on.text === "Boolean") return ["(!!(", first, "))"];
            if (on.text !== "Number") return null;
            return this.isAll(first, ts.TypeFlags.BooleanLike) ? ["((", first, ") ? 1 : 0)"] : this.isAll(first, ts.TypeFlags.NumberLike) ? ["(", first, ")"] : null;
        }
        if (ts.isPropertyAccessExpression(on) && on.name.text === "at" && first && given.length === 1) return this.at(on, first);
        if (!ts.isPropertyAccessExpression(on) || on.questionDotToken) return null;
        const filled = this.filled(node);
        if (filled) return filled;
        if (on.name.text === "flatMap" && first && given.length === 1 && this.isList(on.expression)) return [on.expression, ".map(", first, ").flat()"];
        const of = this.objectIn(node, "values"), values = of && this.valuesOf(of);
        if (values) return [values];
        if (of && this.isConstant(of)) return ["Object.keys(", of, `).map(${NAME} => `, of, `[${NAME} as keyof typeof `, of, "])"];
        if (on.name.text === "concat" && this.isList(on.expression) && given.every(g => this.isList(g) || this.isNoList(g))) {
            return [`[${JOINED}...`, on.expression, ...given.flatMap(g => [this.isList(g) ? ", ..." : ", ", g]), "]"];
        }
        if (on.name.text !== "from" || !ts.isIdentifier(on.expression) || on.expression.text !== "Array" || !this.isOwn(on.expression) || !first || given.length > 2 || !this.isListed(first)) return null;
        return given[1] ? ["[...", first, "].map(", given[1], ")"] : ["[...", first, "]"];
    }

    /** `new Array(9).fill(0)` as `[...Array(9).keys()].map(() => 0)`, and `Array.from({ length: 9 }, (_, i) => i * 2)` as `[...Array(9).keys()].map((i) => i * 2)`. */
    private filled({ expression: on, arguments: given }: ts.CallExpression): Form | null {
        if (!ts.isPropertyAccessExpression(on)) return null;
        const { expression: list, name: { text } } = on, [first, made] = given;
        if (text === "fill" && isArrayOf(list) && this.isOwn(list.expression as ts.Identifier) && first && !made && (isValue(first) || this.stays(first)) && !this.isObject(first)) {
            return ["[...Array(", list.arguments![0]!, ").keys()].map(() => ", first, ")"];
        }
        if (text !== "from" || !ts.isIdentifier(list) || list.text !== "Array" || !this.isOwn(list) || !first || !ts.isObjectLiteralExpression(first) || !made || !ts.isArrowFunction(made) || given.length > 2) return null;
        const [size] = first.properties, [none, at] = made.parameters;
        if (first.properties.length !== 1 || !size || !ts.isPropertyAssignment(size) && !ts.isShorthandPropertyAssignment(size) || size.name.getText() !== "length" || made.parameters.length > 2
            || none && (!ts.isIdentifier(none.name) || this.reads(made.body, none.name)) || at && !ts.isIdentifier(at.name)) return null;
        return ["[...Array(", ts.isPropertyAssignment(size) ? size.initializer : size.name, `).keys()].map((${at ? at.getText() : ""})${made.type ? `: ${made.type.getText()}` : ""} => `, made.body, ")"];
    }

    /** Whether `e` is an object of a class or a type, a list, a Map or a Set, which `fill` puts itself in each place. */
    private isObject(e: ts.Expression): boolean {
        return !!(this.checker.getTypeAtLocation(e).flags & ts.TypeFlags.Object);
    }

    private reads(body: ts.Node, name: ts.Identifier): boolean {
        const symbol = this.checker.getSymbolAtLocation(name), visit = (n: ts.Node): boolean => ts.isIdentifier(n) && this.checker.getSymbolAtLocation(n) === symbol || !!ts.forEachChild(n, visit);
        return visit(body);
    }

    /** `list.at(-1)` as `list[list.length - 1]`, and that of a list which is made there as `made.slice(-1)[0]`. Of a text too. */
    private at(on: ts.PropertyAccessExpression, i: ts.Expression): Form | null {
        const { expression: list, questionDotToken: maybe } = on;
        const last = ts.isPrefixUnaryExpression(i) && i.operator === ts.SyntaxKind.MinusToken && ts.isNumericLiteral(i.operand) ? i.operand.text : null;
        if (!this.isList(list, ts.isOptionalChain(on)) && !this.checker.isTupleType(this.checker.getTypeAtLocation(list)) && !this.isAll(list, ts.TypeFlags.StringLike)) return null;
        if (ts.isNumericLiteral(i)) return [list, `${maybe ? "?.[" : "["}${Number.isInteger(+i.text) ? "" : AT}`, i, "]"];
        if (!this.stays(list)) return last === "1" ? [list, maybe ? "?.slice(-1)[0]" : ".slice(-1)[0]"] : null;
        const count: Form = [list, maybe ? "!.length" : ".length"], open: Form = [list, maybe ? "?.[" : "["];
        if (last) return last === "0" ? [...open, "0]"] : [...open, ...count, ` - ${last}]`];
        const at: Form = ts.isIdentifier(i) || ts.isPropertyAccessExpression(i) ? [i] : ["(", i, ")"];
        return this.isSteady(i) ? [...open, AT, ...at, " < 0 ? ", ...count, " + ", ...at, " : ", i, "]"] : null;
    }

    /** Whether `e` can be worked out twice for the same: `i`, `i - 1`, `Math.floor(this.left / 2)`. */
    private isSteady(e: ts.Expression): boolean {
        if (ts.isParenthesizedExpression(e)) return this.isSteady(e.expression);
        if (ts.isPrefixUnaryExpression(e)) return e.operator !== ts.SyntaxKind.PlusPlusToken && e.operator !== ts.SyntaxKind.MinusMinusToken && this.isSteady(e.operand);
        if (ts.isBinaryExpression(e)) return !isAssignment(e.operatorToken.kind) && this.isSteady(e.left) && this.isSteady(e.right);
        if (ts.isConditionalExpression(e)) return this.isSteady(e.condition) && this.isSteady(e.whenTrue) && this.isSteady(e.whenFalse);
        if (!ts.isCallExpression(e)) return this.stays(e);
        const { expression: on } = e;
        if (callsThreeMath(this.checker, e)) return e.arguments.every(a => this.isSteady(a));
        if (ts.isPropertyAccessExpression(on) && on.name.text === "at" && e.arguments.length === 1) return this.stays(on.expression) && !!this.at(on, e.arguments[0]!);
        return ts.isPropertyAccessExpression(on) && ts.isIdentifier(on.expression) && on.expression.text === "Math" && this.isOwn(on.expression) && on.name.text !== "random" && e.arguments.every(a => this.isSteady(a));
    }

    /** `kind in STATS` as `Object.keys(STATS).includes(kind)`. */
    has(node: ts.BinaryExpression): Form | null {
        const { left, right } = node;
        return node.operatorToken.kind === ts.SyntaxKind.InKeyword && !ts.isPrivateIdentifier(left) && this.isAll(left, ts.TypeFlags.StringLike) && this.isConstant(right) ? ["Object.keys(", right, ").includes(", left, ")"] : null;
    }

    /** Whether `for (const kind in STATS)` goes over a constant's names. */
    isOver(node: ts.ForInStatement): boolean {
        const { initializer: made } = node;
        return ts.isVariableDeclarationList(made) && made.declarations.length === 1 && this.isConstant(node.expression);
    }

    /** STATS of `for (const [kind, stat] of Object.entries(STATS))`. */
    entries(node: ts.ForOfStatement): ts.Expression | null {
        const e = node.expression, of = ts.isCallExpression(e) ? this.objectIn(e, "entries") : null;
        return of && this.isConstant(of) ? of : null;
    }

    /** What `Object.name(of)` is given. */
    private objectIn({ expression: on, arguments: given }: ts.CallExpression, name: string): ts.Expression | null {
        return ts.isPropertyAccessExpression(on) && on.name.text === name && ts.isIdentifier(on.expression) && on.expression.text === "Object" && this.isOwn(on.expression) && given.length === 1 ? given[0]! : null;
    }

    /** `[Kind.Rat, Kind.Orc]`, of an enum of texts. (One of numbers has its names among its values) */
    private valuesOf(e: ts.Expression): string | null {
        const made = ts.isIdentifier(e) ? this.symbolOf(e)?.valueDeclaration : undefined;
        return made && ts.isEnumDeclaration(made) && made.members.length && made.members.every(m => typeof this.checker.getConstantValue(m) === "string" && ts.isIdentifier(m.name))
            ? `[${made.members.map(m => `${e.getText()}.${(m.name as ts.Identifier).text}`).join(", ")}]` : null;
    }

    /** Whether `e` names a constant object outside the classes, or one in it: `STATS`, `CONFIG.stats`. */
    private isConstant(e: ts.Expression): boolean {
        if (ts.isPropertyAccessExpression(e) && ts.isIdentifier(e.name)) return !this.isList(e) && this.isConstant(e.expression);
        const made = ts.isIdentifier(e) ? this.symbolOf(e)?.valueDeclaration : undefined;
        return !!made && ts.isVariableDeclaration(made) && !!(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const) && !!made.initializer && ts.isVariableStatement(made.parent.parent) && isOutside(made.parent.parent) && !this.isList(e);
    }

    private symbolOf(name: ts.Identifier): ts.Symbol | undefined {
        const symbol = this.checker.getSymbolAtLocation(name);
        return symbol && symbol.flags & ts.SymbolFlags.Alias ? this.checker.getAliasedSymbol(symbol) : symbol;
    }

    /** Whether `name` is JavaScript's own. */
    private isOwn(name: ts.Identifier): boolean {
        return !!this.checker.getSymbolAtLocation(name)?.declarations?.every(d => d.getSourceFile().isDeclarationFile);
    }

    private isAll(e: ts.Expression, flags: ts.TypeFlags): boolean {
        return isAll(this.checker.getTypeAtLocation(e), flags);
    }

    /** `orNone`: or nothing. */
    private isList(e: ts.Expression, orNone = false): boolean {
        const type = this.checker.getTypeAtLocation(e);
        return this.checker.isArrayType(orNone ? type.getNonNullableType() : type);
    }

    /** Whether `[...e]` is what `Array.from(e)` gives: of a list, a text, a set, a map's keys or values. */
    private isListed(e: ts.Expression): boolean {
        const type = this.checker.getTypeAtLocation(e);
        return this.isList(e) || isAll(type, ts.TypeFlags.StringLike) || /^(?:Set|ReadonlySet|MapIterator|SetIterator|IterableIterator)$/.test(type.getSymbol()?.name ?? "");
    }

    /** Whether `e` is never a list: `concat` puts in one as it is. */
    private isNoList(e: ts.Expression): boolean {
        const type = this.checker.getTypeAtLocation(e);
        return !(type.flags & (ts.TypeFlags.Any | ts.TypeFlags.Unknown)) && (type.isUnion() ? type.types : [type]).every(t => !this.checker.isArrayType(t) && !this.checker.isTupleType(t) && !(t.flags & ts.TypeFlags.TypeParameter));
    }
}

/** `e` as what something is read of. */
const part = (e: ts.Expression): Form => ts.isLeftHandSideExpression(e) ? [e] : ["(", e, ")"];

/** Whether `e` is a number, a text or a yes or no as it's written. */
function isValue(e: ts.Expression): boolean {
    return ts.isNumericLiteral(e) || ts.isStringLiteralLike(e) || e.kind === ts.SyntaxKind.TrueKeyword || e.kind === ts.SyntaxKind.FalseKeyword || e.kind === ts.SyntaxKind.NullKeyword
        || ts.isPrefixUnaryExpression(e) && ts.isNumericLiteral(e.operand);
}

/** Whether `body`, a loop's, has a `continue` of that loop. */
export function goesOn(body: ts.Node): boolean {
    const visit = (n: ts.Node, isIn: boolean): boolean => ts.isContinueStatement(n) ? n.label ? loopNamed(n) === body.parent : !isIn
        : !ts.isFunctionLike(n) && !ts.isClassLike(n) && !!ts.forEachChild(n, c => visit(c, isIn || ts.isIterationStatement(n, false)));
    return visit(body, false);
}

/** Whether what is after the lines of `body`, put with them, would read one of their variables for another by the name. */
export function hides(body: ts.Block, after: ts.Node): boolean {
    const names = new Set<string>(), named = (name: ts.BindingName): void => ts.isIdentifier(name) ? void names.add(name.text) : name.elements.forEach(e => ts.isOmittedExpression(e) || named(e.name));
    for (const s of body.statements) {
        if (ts.isVariableStatement(s)) s.declarationList.declarations.forEach(d => named(d.name));
        else if ((ts.isFunctionDeclaration(s) || ts.isClassDeclaration(s) || ts.isEnumDeclaration(s)) && s.name) names.add(s.name.text);
    }
    const reads = (n: ts.Node): boolean => ts.isIdentifier(n) && names.has(n.text) || !!ts.forEachChild(n, reads);
    return names.size > 0 && reads(after);
}
