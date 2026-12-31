// What a class reads from outside it: `const TAU = Math.PI * 2;`, `const SPEEDS = [4, 6, 9];`, `const CONST = { ship: { size: 20 } };`,
// a static readonly of a class of the page's. The match can't run the page's code, but what is worked out of constants alone is known as the
// game is built: the number is written where it's read, and a list or a struct is a constant of Purr's. That holds while nothing changes it:
// TypeScript has one object of it, and a line that changes that is found here.

import ts from "@typescript/typescript6";
import { ownName } from "./classes.js";

/** What an expression of constants gives. */
export type Known = number | string | boolean;

/** Something declared outside the classes, and what it starts as. */
export interface Constant {
    readonly name: string;
    readonly symbol: ts.Symbol;
    readonly node: ts.VariableDeclaration | ts.BindingElement | ts.PropertyDeclaration | ts.ExportAssignment;
    readonly start: ts.Expression;
}

/** The methods that change the list, Map or Set they're called on. */
const CHANGES = new Set(["push", "pop", "shift", "unshift", "splice", "sort", "reverse", "fill", "copyWithin", "set", "add", "delete", "clear"]);
/** Those that call a function with each element, by where in that function's parameters the element is. */
const EACH: Readonly<Record<string, number>> = { forEach: 0, map: 0, filter: 0, find: 0, findIndex: 0, findLast: 0, some: 0, every: 0, flatMap: 0, reduce: 1, reduceRight: 1 };
/** Of Math's, those that aren't worked out of what they're given alone. */
const CHANCE = new Set(["random"]);
/** The methods that give a new list, of the same elements. */
const NEW = new Set(["slice", "filter", "concat", "map", "flatMap", "toSorted", "toReversed", "with", "toSpliced"]);

export class Outside {
    private readonly known = new Map<ts.Node, Known | null>();
    private readonly found = new Map<ts.Symbol, Constant | null>();
    private readonly changes = new Map<ts.Symbol, ts.Node | null>();
    private readonly called = new Map<ts.SourceFile, Map<ts.Symbol, Set<string>>>();
    private written: Map<ts.Node, ts.Node> | undefined;

    /**
     * `sources`: every file of the project's own. `numberOf`: the number an enum's member is. `simulates`: whether a class is the match's,
     * whose own code the lowering follows an object through.
     */
    constructor(private readonly checker: ts.TypeChecker, private readonly sources: readonly ts.SourceFile[],
                private readonly numberOf: (e: ts.Expression) => number | undefined, private readonly simulates: (cls: ts.ClassDeclaration) => boolean) {}

    /** The constant that `e` names: `TAU`, `Config.SPEED` of an `import * as Config` or of a class's static. Null for anything else. */
    named(e: ts.Expression): Constant | null {
        e = bare(e);
        const name = ts.isIdentifier(e) ? e : ts.isPropertyAccessExpression(e) && ts.isIdentifier(e.name) && ts.isIdentifier(bare(e.expression)) ? e.name : null;
        let symbol = !name ? undefined : ts.isShorthandPropertyAssignment(name.parent) ? this.checker.getShorthandAssignmentValueSymbol(name.parent) : this.checker.getSymbolAtLocation(name);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        if (!symbol) return null;
        let found = this.found.get(symbol);
        if (found === undefined) {
            this.found.set(symbol, null); // (`const { a } = a`)
            this.found.set(symbol, found = this.constantOf(symbol));
        }
        return found;
    }

    private constantOf(symbol: ts.Symbol): Constant | null {
        const node = symbol.valueDeclaration ?? symbol.declarations?.[0], file = node?.getSourceFile();
        if (!node || !file || ts.isSourceFile(node) || file.isDeclarationFile || !this.sources.includes(file)) return null;
        const as = (start: ts.Expression | undefined): Constant | null => !start ? null
            : { name: ts.isExportAssignment(node) ? "default" : symbol.name, symbol, node: node as Constant["node"], start };
        if (ts.isExportAssignment(node)) return as(node.expression);
        if (ts.isPropertyDeclaration(node)) {
            const flags = ts.getCombinedModifierFlags(node), cls = node.parent;
            return flags & ts.ModifierFlags.Static && flags & ts.ModifierFlags.Readonly && ts.isClassDeclaration(cls) && !this.simulates(cls) ? as(node.initializer) : null;
        }
        for (let around: ts.Node = node.parent; !ts.isSourceFile(around); around = around.parent) if (ts.isFunctionLike(around) || ts.isClassLike(around)) return null;
        if (ts.isVariableDeclaration(node)) return ts.isVariableStatement(node.parent.parent) ? as(node.initializer) : null;
        return ts.isBindingElement(node) ? as(this.taken(node)) : null;
    }

    /** `SPEED` of `const { SPEED } = CONFIG;`, as CONFIG has it. */
    private taken(e: ts.BindingElement): ts.Expression | undefined {
        const pattern = e.parent, on = pattern.parent, from = ts.isVariableDeclaration(on) ? on.initializer : ts.isBindingElement(on) ? this.taken(on) : undefined;
        const whole = from && !e.dotDotDotToken && !e.initializer ? this.literal(from) : undefined;
        if (!whole) return undefined;
        if (ts.isArrayBindingPattern(pattern)) return this.member(whole, pattern.elements.indexOf(e));
        const name = e.propertyName ?? e.name;
        return ts.isIdentifier(name) || ts.isStringLiteral(name) ? this.member(whole, name.text) : undefined;
    }

    /** What `e` gives, where that is worked out of constants alone: a number, a text or a boolean. Undefined for anything else. */
    value(e: ts.Expression): Known | undefined {
        e = bare(e);
        const had = this.known.get(e);
        if (had !== undefined) return had ?? undefined;
        this.known.set(e, null); // One that needs itself has none
        const value = this.worked(e);
        this.known.set(e, value ?? null);
        return value;
    }

    private worked(e: ts.Expression): Known | undefined {
        if (ts.isNumericLiteral(e)) return Number(e.text.replace(/_/g, ""));
        if (ts.isStringLiteral(e) || ts.isNoSubstitutionTemplateLiteral(e)) return e.text;
        if (e.kind === ts.SyntaxKind.TrueKeyword) return true;
        if (e.kind === ts.SyntaxKind.FalseKeyword) return false;
        if (ts.isTemplateExpression(e)) {
            let text = e.head.text;
            for (const span of e.templateSpans) {
                const value = this.value(span.expression);
                if (value === undefined) return undefined;
                text += `${value}${span.literal.text}`;
            }
            return text;
        }
        if (ts.isPrefixUnaryExpression(e)) {
            const value = this.value(e.operand);
            if (value === undefined) return undefined;
            switch (e.operator) {
            case ts.SyntaxKind.MinusToken: return typeof value === "number" ? -value : undefined;
            case ts.SyntaxKind.PlusToken: return Number(value);
            case ts.SyntaxKind.TildeToken: return typeof value === "number" ? ~value : undefined;
            case ts.SyntaxKind.ExclamationToken: return !value;
            }
            return undefined;
        }
        if (ts.isConditionalExpression(e)) {
            const test = this.value(e.condition);
            return test === undefined ? undefined : this.value(test ? e.whenTrue : e.whenFalse);
        }
        if (ts.isBinaryExpression(e)) return this.sum(e);
        const member = this.numberOf(e);
        if (member !== undefined) return member;
        if (ts.isPropertyAccessExpression(e) && this.isMath(e.expression)) {
            const value = (Math as unknown as Record<string, unknown>)[e.name.text];
            return typeof value === "number" ? value : undefined;
        }
        if (ts.isCallExpression(e)) {
            if (!ts.isPropertyAccessExpression(e.expression) || !this.isMath(e.expression.expression) || CHANCE.has(e.expression.name.text)) return undefined;
            const work = (Math as unknown as Record<string, unknown>)[e.expression.name.text];
            const given = e.arguments.flatMap((a): readonly (Known | undefined)[] => {
                if (!ts.isSpreadElement(a)) return [this.value(a)];
                const list = this.literal(a.expression);
                return list && ts.isArrayLiteralExpression(list) && this.items(list)?.map(i => this.value(i)) || [undefined];
            });
            return typeof work === "function" && given.every(a => typeof a === "number") ? (work as (...of: number[]) => number)(...given as number[]) : undefined;
        }
        if (ts.isPropertyAccessExpression(e) && e.name.text === "length") {
            const text = this.value(e.expression), list = text === undefined ? this.literal(e.expression) : undefined;
            if (typeof text === "string") return text.length;
            if (list && ts.isArrayLiteralExpression(list)) return this.items(list)?.length;
        }
        const start = this.read(e);
        return start && this.value(start);
    }

    private sum(e: ts.BinaryExpression): Known | undefined {
        const a = this.value(e.left), op = e.operatorToken.kind;
        if (a === undefined) return undefined;
        if (op === ts.SyntaxKind.AmpersandAmpersandToken) return a ? this.value(e.right) : a;
        if (op === ts.SyntaxKind.BarBarToken) return a ? a : this.value(e.right);
        if (op === ts.SyntaxKind.QuestionQuestionToken) return a;
        const b = this.value(e.right);
        if (b === undefined) return undefined;
        if (op === ts.SyntaxKind.PlusToken) return typeof a === "number" && typeof b === "number" ? a + b : typeof a === "string" || typeof b === "string" ? `${a}${b}` : undefined;
        if (op === ts.SyntaxKind.EqualsEqualsEqualsToken) return a === b;
        if (op === ts.SyntaxKind.ExclamationEqualsEqualsToken) return a !== b;
        if (typeof a !== "number" || typeof b !== "number") return undefined;
        switch (op) {
        case ts.SyntaxKind.MinusToken: return a - b;
        case ts.SyntaxKind.AsteriskToken: return a * b;
        case ts.SyntaxKind.SlashToken: return a / b;
        case ts.SyntaxKind.PercentToken: return a % b;
        case ts.SyntaxKind.AsteriskAsteriskToken: return a ** b;
        case ts.SyntaxKind.LessThanLessThanToken: return a << b;
        case ts.SyntaxKind.GreaterThanGreaterThanToken: return a >> b;
        case ts.SyntaxKind.GreaterThanGreaterThanGreaterThanToken: return a >>> b;
        case ts.SyntaxKind.BarToken: return a | b;
        case ts.SyntaxKind.AmpersandToken: return a & b;
        case ts.SyntaxKind.CaretToken: return a ^ b;
        case ts.SyntaxKind.LessThanToken: return a < b;
        case ts.SyntaxKind.LessThanEqualsToken: return a <= b;
        case ts.SyntaxKind.GreaterThanToken: return a > b;
        case ts.SyntaxKind.GreaterThanEqualsToken: return a >= b;
        }
        return undefined;
    }

    private isMath(e: ts.Expression): boolean {
        return ts.isIdentifier(e) && e.text === "Math" && !!this.checker.getSymbolAtLocation(e)?.declarations?.every(d => d.getSourceFile().isDeclarationFile);
    }

    /** What the constant or the part of one that `e` names is written as: `20` for CONST.ship.size. Undefined where `e` names none, or one that changes. */
    private read(e: ts.Expression): ts.Expression | undefined {
        const constant = this.named(e);
        if (constant) return this.changed(constant) ? undefined : constant.start;
        if (!ts.isPropertyAccessExpression(e) && !ts.isElementAccessExpression(e)) return undefined;
        const of = this.literal(e.expression), key = ts.isPropertyAccessExpression(e) ? e.name.text : of && this.value(e.argumentExpression);
        return of && key !== undefined && typeof key !== "boolean" ? this.member(of, key) : undefined;
    }

    /** The constant that `e` names or is a part of: CONST of `CONST.ship.size`. */
    root(e: ts.Expression): Constant | null {
        for (e = bare(e); ; e = bare(e.expression)) {
            const constant = this.named(e);
            if (constant || !ts.isPropertyAccessExpression(e) && !ts.isElementAccessExpression(e)) return constant;
        }
    }

    /** `e` itself, or what the constant it names is written as, through every name on the way. */
    follow(e: ts.Expression): ts.Expression {
        const seen = new Set<ts.Node>();
        for (e = bare(e); !seen.has(e); ) {
            seen.add(e);
            const next = this.read(e) ?? this.frozen(e);
            if (!next) return e;
            e = bare(next);
        }
        return e;
    }

    /** `{ ... }` of `Object.freeze({ ... })`. */
    private frozen(e: ts.Expression): ts.Expression | undefined {
        return ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "freeze" && e.expression.expression.getText() === "Object" ? e.arguments[0] : undefined;
    }

    /** The list or the object that `e` is or names. */
    literal(e: ts.Expression): ts.ArrayLiteralExpression | ts.ObjectLiteralExpression | undefined {
        const at = this.follow(e);
        return ts.isArrayLiteralExpression(at) || ts.isObjectLiteralExpression(at) ? at : undefined;
    }

    /** The items of a list, those of `...OTHER` too. Undefined where some aren't known. */
    items(list: ts.ArrayLiteralExpression): readonly ts.Expression[] | undefined {
        const items: ts.Expression[] = [];
        for (const e of list.elements) {
            if (ts.isOmittedExpression(e)) return undefined;
            if (!ts.isSpreadElement(e)) {
                items.push(e);
                continue;
            }
            const of = this.literal(e.expression), more = of && ts.isArrayLiteralExpression(of) ? this.items(of) : undefined;
            if (!more) return undefined;
            items.push(...more);
        }
        return items;
    }

    /** What each name of an object is, those of `...BASE` too, the last of a name's. Undefined where some aren't known. */
    fields(object: ts.ObjectLiteralExpression): ReadonlyMap<string, ts.Expression> | undefined {
        const fields = new Map<string, ts.Expression>();
        for (const p of object.properties) {
            if (ts.isSpreadAssignment(p)) {
                const of = this.literal(p.expression), more = of && ts.isObjectLiteralExpression(of) ? this.fields(of) : undefined;
                if (!more) return undefined;
                for (const [name, value] of more) fields.set(name, value);
                continue;
            }
            const name = ts.isComputedPropertyName(p.name!) ? this.value(p.name.expression) : ts.isPrivateIdentifier(p.name!) ? undefined : (p.name as ts.Identifier).text;
            if (name === undefined || !ts.isPropertyAssignment(p) && !ts.isShorthandPropertyAssignment(p)) return undefined;
            fields.set(`${name}`, ts.isPropertyAssignment(p) ? p.initializer : p.name);
        }
        return fields;
    }

    private member(of: ts.ArrayLiteralExpression | ts.ObjectLiteralExpression, key: string | number): ts.Expression | undefined {
        if (ts.isArrayLiteralExpression(of)) return typeof key === "number" ? this.items(of)?.[key] : undefined;
        return this.fields(of)?.get(`${key}`);
    }

    // ------------------------------------------------------------------------------------------------------------ what changes one

    /** The first line that changes `constant` or what is in it. Null where none does. */
    changed(constant: Constant): ts.Node | null {
        const { symbol, node } = constant;
        let found = this.changes.get(symbol);
        if (found !== undefined) return found;
        this.changes.set(symbol, null);
        const holds = this.holds(this.checker.getTypeOfSymbol(symbol)), fixed = ts.isExportAssignment(node) || ts.isPropertyDeclaration(node)
            || (ts.getCombinedNodeFlags(node) & ts.NodeFlags.Const) !== 0;
        found = !holds && fixed || holds && isAsConst(constant.start) ? null : this.changedBy(symbol, new Set(), true);
        this.changes.set(symbol, found);
        return found;
    }

    /** Whether a value of `type` is an object that a line can change: not a text or a number, and not a Vec3, which never changes. */
    private holds(type: ts.Type): boolean {
        type = this.checker.getNonNullableType(type);
        if (type.isUnion()) return type.types.some(t => this.holds(t));
        return !!(type.flags & (ts.TypeFlags.Object | ts.TypeFlags.Any | ts.TypeFlags.Intersection)) && !/^(?:Vec2|Vec3|Quat|Int3)$/.test(ownName(this.checker, type.getSymbol()) ?? "");
    }

    /** The first line that changes what the name `symbol` has, by that name or by one that is given it. */
    private changedBy(symbol: ts.Symbol, seen: Set<ts.Symbol>, itself = false, fresh = false): ts.Node | null {
        if (seen.has(symbol)) return null;
        seen.add(symbol);
        for (const file of this.sources) {
            const names = this.namesIn(file, symbol);
            if (![...names].some(name => file.text.includes(name))) continue;
            let by: ts.Node | null = null;
            const visit = (n: ts.Node): void => {
                if (by || ts.isTypeNode(n) || ts.isImportDeclaration(n) || ts.isExportDeclaration(n)) return;
                if (ts.isIdentifier(n) && names.has(n.text) && n.parent !== symbol.valueDeclaration && this.is(n, symbol)) {
                    const at = ts.isPropertyAccessExpression(n.parent) && n.parent.name === n ? n.parent : n;
                    if (itself || !isGiven(at)) by = this.changedAt(at, seen, fresh); // (One that is given another object from there on changes none)
                    return;
                }
                ts.forEachChild(n, visit);
            };
            visit(file);
            if (by) return by;
        }
        return null;
    }

    private is(n: ts.Identifier, symbol: ts.Symbol): boolean {
        let at = ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
        if (at && at.flags & ts.SymbolFlags.Alias) at = this.checker.getAliasedSymbol(at);
        return at === symbol;
    }

    /** What `file` calls `symbol`: `import { SPEED as FAST }`, `import config from "./config"`. */
    private namesIn(file: ts.SourceFile, symbol: ts.Symbol): ReadonlySet<string> {
        let called = this.called.get(file);
        if (!called) {
            this.called.set(file, called = new Map());
            for (const line of file.statements) {
                const clause = ts.isImportDeclaration(line) ? line.importClause : undefined, named = clause?.namedBindings;
                for (const name of [clause?.name, ...named && ts.isNamedImports(named) ? named.elements.map(e => e.name) : []]) {
                    const at = name && this.checker.getSymbolAtLocation(name);
                    if (!at || !(at.flags & ts.SymbolFlags.Alias)) continue;
                    const to = this.checker.getAliasedSymbol(at);
                    called.set(to, (called.get(to) ?? new Set()).add(name.text));
                }
            }
        }
        return new Set([symbol.name, ...called.get(symbol) ?? []]);
    }

    /** The line that changes the object of `e`, or of what is in it, from where `e` names it. `fresh`: it's a list of its own, with the same objects in it. */
    private changedAt(e: ts.Expression, seen: Set<ts.Symbol>, fresh = false): ts.Node | null {
        for (let at: ts.Expression = e; ;) {
            const up = at.parent;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up)) at = up;
            else if (isGiven(at)) return at;
            else if (!this.holds(this.checker.getTypeAtLocation(at))) return null;
            else if ((ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) && up.expression === at) {
                const call = ts.isCallExpression(up.parent) && up.parent.expression === up ? up.parent : null;
                if (!call) {
                    if (fresh && isGiven(up)) return null;
                    fresh = false;
                    at = up;
                    continue;
                }
                const name = ts.isPropertyAccessExpression(up) ? up.name.text : "";
                if (CHANGES.has(name) && !fresh) return call;
                const each = EACH[name], by = each === undefined ? undefined : call.arguments[0];
                if (by && (ts.isArrowFunction(by) || ts.isFunctionExpression(by)) && by.parameters[each!]) {
                    const found = this.changedIn(by.parameters[each!]!.name, seen);
                    if (found) return found;
                }
                fresh = NEW.has(name) || fresh && CHANGES.has(name); // (`all.sort()` gives all)
                at = call;
            } else if (ts.isBinaryExpression(up) && /^(?:\|\||&&|\?\?)$/.test(up.operatorToken.getText()) || ts.isConditionalExpression(up) && up.condition !== at) at = up;
            else if (ts.isVariableDeclaration(up) && up.initializer === at) return this.changedIn(up.name, seen, fresh);
            else if (ts.isForOfStatement(up) && up.expression === at) return ts.isVariableDeclarationList(up.initializer) ? this.changedIn(up.initializer.declarations[0]!.name, seen) : null;
            else if ((ts.isCallExpression(up) || ts.isNewExpression(up)) && up.arguments?.includes(at)) {
                const next = this.givenTo(up, up.arguments.indexOf(at), at, seen);
                if (next !== "goes on") return next;
                at = up;
            } else if (ts.isSpreadElement(up) || ts.isSpreadAssignment(up) || ts.isPropertyAssignment(up) || ts.isShorthandPropertyAssignment(up) || ts.isArrayLiteralExpression(up)
                || ts.isReturnStatement(up) || ts.isArrowFunction(up) || ts.isBinaryExpression(up) && up.right === at && up.operatorToken.kind === ts.SyntaxKind.EqualsToken) return this.lost(at);
            else return null;
        }
    }

    /** ...of what the names in `name` are given: a variable's, a parameter's, those of `{ size, speed }`. */
    private changedIn(name: ts.BindingName, seen: Set<ts.Symbol>, fresh = false): ts.Node | null {
        if (ts.isIdentifier(name)) {
            const symbol = this.checker.getSymbolAtLocation(name);
            return symbol && this.holds(this.checker.getTypeAtLocation(name)) ? this.changedBy(symbol, seen, false, fresh) : null;
        }
        for (const e of name.elements) {
            const found = ts.isBindingElement(e) ? this.changedIn(e.name, seen) : null;
            if (found) return found;
        }
        return null;
    }

    /** ...by what a call does with it. "goes on" where the call gives it, or what is in it, back. */
    private givenTo(call: ts.CallExpression | ts.NewExpression, at: number, given: ts.Expression, seen: Set<ts.Symbol>): ts.Node | null | "goes on" {
        const declared = this.checker.getResolvedSignature(call)?.declaration, file = declared?.getSourceFile();
        if (declared && file && this.sources.includes(file)) {
            const param = declared.parameters[at] ?? declared.parameters.at(-1);
            return param && ts.isParameter(param) ? this.changedIn(param.name, seen) : null;
        }
        const name = call.expression.getText().replace(/\s+/g, "");
        if (name === "Object.assign") return at === 0 ? call : null;
        if (/^(?:Object\.(?:values|entries|freeze)|Array\.from)$/.test(name)) return "goes on";
        // gui.add(CONFIG, "speed"): a panel that sets a part of it by its name
        const has = this.checker.getNonNullableType(this.checker.getTypeAtLocation(given));
        return (call.arguments ?? []).some(a => a !== given && ts.isStringLiteralLike(a) && !!has.getProperty(a.text)) && !name.startsWith("Object.") ? call : null;
    }

    /** The line of the page's that sets a part of what `e` is, by whatever has it now: `e` was put where no name follows it. */
    private lost(e: ts.Expression): ts.Node | null {
        for (let at: ts.Node = e; at; at = at.parent) if (ts.isClassDeclaration(at) && this.simulates(at)) return null; // (Sharing finds these)
        if (!this.written) {
            const written = this.written = new Map<ts.Node, ts.Node>();
            const visit = (n: ts.Node): void => {
                if (ts.isTypeNode(n) || ts.isClassDeclaration(n) && this.simulates(n)) return;
                if (ts.isPropertyAccessExpression(n) && isGiven(n)) for (const d of this.checker.getSymbolAtLocation(n.name)?.declarations ?? []) if (!written.has(d)) written.set(d, n);
                ts.forEachChild(n, visit);
            };
            for (const file of this.sources) visit(file);
        }
        const seen = new Set<ts.Type>(), look = (type: ts.Type): ts.Node | null => {
            type = this.checker.getNonNullableType(type);
            if (seen.has(type) || !this.holds(type)) return null;
            seen.add(type);
            const parts = this.checker.isArrayType(type) || this.checker.isTupleType(type) ? this.checker.getTypeArguments(type as ts.TypeReference).map(look)
                : type.getProperties().filter(p => p.valueDeclaration && this.sources.includes(p.valueDeclaration.getSourceFile()))
                    .map(p => p.declarations!.map(d => this.written!.get(d)).find(Boolean) ?? look(this.checker.getTypeOfSymbol(p)));
            return parts.find(Boolean) ?? null;
        };
        return look(this.checker.getTypeAtLocation(e));
    }
}

/** `e` without what says its type and its parentheses. */
export function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e) || ts.isTypeAssertionExpression(e)) e = e.expression;
    return e;
}

/** Whether TypeScript lets no line change it: `{ ... } as const`. */
function isAsConst(e: ts.Expression): boolean {
    while (ts.isParenthesizedExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    return (ts.isAsExpression(e) || ts.isTypeAssertionExpression(e)) && ts.isConstTypeReference(e.type);
}

/** Whether a line gives `e` another value: `e = 1`, `e += 1`, `e++`, `delete e`, `[e, other] = [other, e]`. */
function isGiven(e: ts.Expression): boolean {
    let at: ts.Node = e, up = e.parent;
    if ((ts.isPrefixUnaryExpression(up) || ts.isPostfixUnaryExpression(up)) && (up.operator === ts.SyntaxKind.PlusPlusToken || up.operator === ts.SyntaxKind.MinusMinusToken)
        || ts.isDeleteExpression(up)) return true;
    if (ts.isForOfStatement(up) || ts.isForInStatement(up)) return up.initializer === at;
    while (ts.isArrayLiteralExpression(up) || ts.isObjectLiteralExpression(up) || ts.isPropertyAssignment(up) && up.initializer === at || ts.isSpreadElement(up)) {
        at = up;
        up = up.parent;
    }
    return ts.isBinaryExpression(up) && up.left === at && up.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && up.operatorToken.kind <= ts.SyntaxKind.LastAssignment;
}
