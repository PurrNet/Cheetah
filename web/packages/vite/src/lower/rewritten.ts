/**
 * Lines the lowering reads as others that do the same: `const { x, y } = this.at;` as `const x = this.at.x, y = this.at.y;`,
 * `[a, b] = [b, a];` as the lines that swap them, and `list.forEach(v => { ... })` as a loop. They're written before
 * anything else looks at the code, in memory alone, so what is asked of a loop or a variable is asked in one place. The page
 * keeps the file as it is, every line stays where it was, and what is said of the code is said of the developer's own (Written).
 */
import ts from "@typescript/typescript6";
import { writesIn } from "./effects.js";

/** The file's own text from `from`, or what is written in its place there. */
interface Piece {
    readonly text: string;
    readonly from: number;
    readonly own: boolean;
}

/** `forEach`'s loop, by what is in each turn's first and second place. */
interface Each {
    readonly over: "list" | "map" | "set";
    readonly list: ts.Expression;
    readonly maybe: boolean;
    readonly body: ts.ConciseBody;
    readonly value: ts.BindingName | undefined;
    readonly key: ts.Identifier | undefined;
    readonly leaves: readonly ts.ReturnStatement[];
}

/** A function's parameters that are taken apart are in one of its own, by these names. */
interface Part {
    readonly name: ts.Identifier;
    readonly as: Piece[];
}

/** Before what a loop is over that goes no further than the list had as it began, as `forEach` doesn't. */
const NO_FURTHER = "/*forEach*/";
/** A count's type, in a file that may import no i32. */
const COUNT = 'import("@purrnet/cheetah").i32';
const PAGES = /\b(view|viewCall|local)\b/;

/** Whether the loop `node` goes over what its list had as it began, and no further. */
export function goesNoFurther(node: ts.ForOfStatement): boolean {
    return node.getSourceFile().text.slice(node.expression.pos, node.expression.getStart()).includes(NO_FURTHER);
}

/** A file as the lowering reads it, and where each place in it is in the developer's. */
export class Written {
    readonly text: string;
    private readonly starts: number[] = [];

    constructor(readonly file: ts.SourceFile, private readonly pieces: readonly Piece[], private readonly names: ReadonlyMap<string, string>) {
        let at = 0;
        for (const piece of pieces) {
            this.starts.push(at);
            at += piece.text.length;
        }
        this.text = pieces.map(p => p.text).join("");
    }

    /** Where `at` in this text is in the developer's. */
    place(at: number): number {
        let low = 0, high = this.starts.length - 1;
        while (low < high) {
            const middle = (low + high + 1) >> 1;
            if (this.starts[middle]! <= at) low = middle;
            else high = middle - 1;
        }
        const piece = this.pieces[low]!;
        return piece.own ? piece.from + Math.min(at - this.starts[low]!, piece.text.length) : piece.from;
    }

    /** `said` with what the developer wrote for each name that is only here, and for what is read by one: `x` for `given1.x`. */
    named(said: string): string {
        if (!said.includes("given")) return said;
        for (const [as, own] of [...this.names].sort((a, b) => b[0].length - a[0].length)) said = said.replaceAll(as, own);
        return said;
    }
}

/** What `from` and the files of `sources` they import are read as, by their names: only those that are read otherwise. */
export function rewritten(program: ts.Program, from: readonly ts.SourceFile[], sources: readonly ts.SourceFile[]): Map<string, Written> {
    const checker = program.getTypeChecker(), found = new Map<string, Written>(), all = new Set(sources), asked = new Set(from);
    for (const file of asked) { // (Which grows as it goes)
        for (const s of file.statements) {
            const of = (ts.isImportDeclaration(s) || ts.isExportDeclaration(s)) && s.moduleSpecifier ? checker.getSymbolAtLocation(s.moduleSpecifier)?.valueDeclaration : undefined;
            if (of && ts.isSourceFile(of) && all.has(of)) asked.add(of);
        }
        const written = new Rewriter(checker, file).written();
        if (written) found.set(file.fileName, written);
    }
    return found;
}

class Rewriter {
    private readonly names = new Map<string, string>();
    private readonly known = new Map<ts.Node, boolean>();
    private readonly eachs = new Map<ts.ExpressionStatement, Each | null>();
    /** The parameter that a destructured one is read as. */
    private readonly taken = new Map<ts.ParameterDeclaration, string>();
    /** What the names of a function that is one expression are read as in it: `given1.x` */
    private readonly read = new Map<ts.Symbol, Piece[]>();
    /** The returns of the `forEach` being written, which only end its turn. */
    private readonly turns = new Set<ts.Node>();
    private count = 0;

    constructor(private readonly checker: ts.TypeChecker, private readonly file: ts.SourceFile) {}

    written(): Written | null {
        return this.changes(this.file) ? new Written(this.file, this.of(this.file), this.names) : null;
    }

    // ---------------------------------------------------------------------------------------------------- what is read otherwise

    /** Whether anything in `node` is: only in what a class does, and nothing of the page's. */
    private changes(node: ts.Node): boolean {
        let known = this.known.get(node);
        if (known === undefined) {
            known = !ts.isTypeNode(node) && !this.isPages(node) && (this.isOther(node) || !!ts.forEachChild(node, n => this.changes(n)));
            this.known.set(node, known);
        }
        return known;
    }

    private isPages(node: ts.Node): boolean {
        if (ts.isClassElement(node) && ts.canHaveDecorators(node)) return !!ts.getDecorators(node)?.some(d => PAGES.test(d.getText(this.file)));
        return ts.isCallExpression(node) && ts.isIdentifier(node.expression) && node.expression.text === "View";
    }

    private isOther(node: ts.Node): boolean {
        const is = ts.isVariableDeclaration(node) ? !ts.isIdentifier(node.name) && !!node.initializer && ts.isVariableStatement(node.parent.parent) && this.canRead(node.name)
            : ts.isForOfStatement(node) ? this.canLoop(node)
            : ts.isExpressionStatement(node) ? !!this.eachOf(node) || this.canSet(node)
            : ts.isParameter(node) && !ts.isIdentifier(node.name) && this.canTake(node);
        return is && !!ts.findAncestor(node, ts.isClassLike);
    }

    // ---------------------------------------------------------------------------------------------------- text

    private own(from: number, to: number): Piece[] {
        return from < to ? [{ text: this.file.text.slice(from, to), from, own: true }] : [];
    }

    private put(text: string, at: ts.Node): Piece[] {
        return text ? [{ text, from: at.getStart(this.file), own: false }] : [];
    }

    /** The line ends between two places, which what is written for them has too. */
    private ends(from: number, to: number): Piece[] {
        const count = this.file.text.slice(from, to).split("\n").length - 1;
        return count ? [{ text: "\n".repeat(count), from, own: false }] : [];
    }

    /** `node` as it's read, with what is before it, `from` there on. */
    private of(node: ts.Node, from = node.pos): Piece[] {
        if (!this.changes(node) && !this.read.size && !this.turns.size) return this.own(from, node.end);
        return [...this.own(from, node.getStart(this.file)), ...this.bare(node)];
    }

    private bare(node: ts.Node): Piece[] {
        const start = node.getStart(this.file);
        if (ts.isIdentifier(node)) return this.identifier(node);
        if (this.turns.has(node)) return this.turnEnds(node as ts.ReturnStatement);
        if (this.changes(node) && this.isOther(node)) {
            if (ts.isVariableDeclaration(node)) return this.declared(node);
            if (ts.isForOfStatement(node)) return this.loop(node);
            if (ts.isParameter(node)) return this.parameter(node);
            if (ts.isExpressionStatement(node)) return this.eachOf(node) ? this.each(node, this.eachOf(node)!) : this.sets(node);
        }
        const all: Piece[] = [];
        let at = start;
        ts.forEachChild(node, child => {
            all.push(...this.own(at, child.pos));
            at = Math.max(at, child.pos); // (What is before the first thing in it is before it too)
            const apart = ts.isFunctionLike(node) && ts.isBlock(child) ? node.parameters.filter(p => this.taken.has(p)) : [];
            all.push(...apart.length ? [...this.own(at, child.getStart(this.file)),
                ...this.block(child as ts.Block, apart.flatMap(p => this.starts(p.name as ts.BindingPattern, this.taken.get(p)!, child)))] : this.of(child, at));
            at = child.end;
        });
        if (ts.isFunctionLike(node)) for (const p of node.parameters) if (this.taken.has(p)) for (const n of namesIn(p.name)) this.read.delete(this.checker.getSymbolAtLocation(n)!);
        return [...all, ...this.own(at, node.end)];
    }

    private identifier(node: ts.Identifier): Piece[] {
        const start = node.getStart(this.file), up = node.parent;
        if (this.read.size && !(ts.isPropertyAssignment(up) && up.name === node)) {
            const short = ts.isShorthandPropertyAssignment(up), symbol = short ? this.checker.getShorthandAssignmentValueSymbol(up) : this.checker.getSymbolAtLocation(node);
            const as = symbol && this.read.get(symbol);
            if (as) return [...short ? [...this.own(start, node.end), ...this.put(": ", node)] : [], ...as.map(p => ({ ...p, from: p.own ? p.from : start }))];
        }
        return this.own(start, node.end);
    }

    /** The lines of `body` after `first`, which come before them: after a constructor's `super(...)`. */
    private block(body: ts.Block, first: readonly Piece[]): Piece[] {
        const start = body.getStart(this.file), above = body.statements[0], after = above && ts.isExpressionStatement(above) && ts.isCallExpression(above.expression)
            && above.expression.expression.kind === ts.SyntaxKind.SuperKeyword ? above : undefined;
        const all = [...this.own(start, start + 1), ...after ? [] : [...this.put(" ", body), ...first]];
        let at = start + 1;
        for (const s of body.statements) {
            all.push(...this.own(at, s.pos), ...this.of(s), ...s === after ? [...this.put(" ", s), ...first] : []);
            at = s.end;
        }
        return [...all, ...this.own(at, body.end)];
    }

    /** The body of a loop, after `first`. */
    private turn(body: ts.Node, first: readonly Piece[]): Piece[] {
        if (ts.isBlock(body)) return this.block(body, first);
        return [...this.put("{ ", body), ...first, ...this.bare(body), ...this.put(ts.isExpression(body) ? "; }" : " }", body)];
    }

    /** A name for a value that is worked out once, said as what it's of. */
    private name(of: ts.Node): string {
        let name: string;
        do name = `given${++this.count}`; while (this.file.text.includes(name));
        this.names.set(name, of.getText(this.file).replace(/\s+/g, " "));
        return name;
    }

    // ---------------------------------------------------------------------------------------------------- { x, y }

    /** Whether each name in `pattern` is a field's or an item's: no `...rest`, no `[key]`, and no fallback for what may be null too. */
    private canRead(pattern: ts.BindingPattern): boolean {
        const type = this.typeOf(pattern), list = ts.isArrayBindingPattern(pattern), whole = this.wholeOf(pattern);
        if (list && !this.checker.isArrayType(type) && !whole) return false;
        return pattern.elements.every((e, i) => {
            if (ts.isOmittedExpression(e)) return !whole;
            if (e.dotDotDotToken || e.propertyName && !ts.isIdentifier(e.propertyName) || !ts.isIdentifier(e.name) && !this.canRead(e.name)) return false;
            if (whole) return ts.isIdentifier(e.name) && !e.initializer && i < whole.length;
            return !e.initializer || ts.isIdentifier(e.name) && (list || !this.mayBe(type, nameOf(e), ts.TypeFlags.Null));
        });
    }

    /** The values of `const [a, b] = [1, 2]`, each of which is one name's. */
    private wholeOf(pattern: ts.BindingPattern): readonly ts.Expression[] | null {
        const from = ts.isArrayBindingPattern(pattern) && ts.isVariableDeclaration(pattern.parent) ? pattern.parent.initializer : undefined;
        return from && ts.isArrayLiteralExpression(from) && from.elements.length === pattern.elements.length && !from.elements.some(e => ts.isSpreadElement(e) || ts.isOmittedExpression(e)) ? from.elements : null;
    }

    private typeOf(node: ts.Node): ts.Type {
        return this.checker.getNonNullableType(this.checker.getTypeAtLocation(node));
    }

    private mayBe(type: ts.Type, field: string, flag: ts.TypeFlags): boolean {
        const symbol = type.getProperty(field), of = symbol && this.checker.getTypeOfSymbol(symbol);
        return !!of && (flag === ts.TypeFlags.Undefined && !!(symbol.flags & ts.SymbolFlags.Optional) || (of.isUnion() ? of.types : [of]).some(t => !!(t.flags & (flag | ts.TypeFlags.Any))));
    }

    /** Every name in `pattern` with what it's read as, where what it takes apart is `from`. */
    private parts(pattern: ts.BindingPattern, from: readonly Piece[]): Part[] {
        const type = this.typeOf(pattern), list = ts.isArrayBindingPattern(pattern);
        return pattern.elements.flatMap((e, i) => {
            if (ts.isOmittedExpression(e)) return [];
            const as = [...from, ...this.put(list ? `[${i}]` : `.${nameOf(e)}`, e)];
            if (!ts.isIdentifier(e.name)) return this.parts(e.name, as);
            return [{ name: e.name, as: e.initializer && (list || this.mayBe(type, nameOf(e), ts.TypeFlags.Undefined)) ? this.or(as, e.initializer) : as }];
        });
    }

    private or(value: readonly Piece[], other: ts.Expression): Piece[] {
        return [...this.put("(", other), ...value, ...this.put(" ?? ", other), ...this.bare(other), ...this.put(")", other)];
    }

    /** Whether `e` is the same each time it's worked out, where nothing runs in between: a variable, a field of it. */
    private stays(e: ts.Expression): boolean {
        while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e)) e = e.expression;
        if (ts.isIdentifier(e) || e.kind === ts.SyntaxKind.ThisKeyword || ts.isNumericLiteral(e)) return true;
        if (ts.isElementAccessExpression(e)) return !e.questionDotToken && this.stays(e.expression) && this.stays(e.argumentExpression);
        return ts.isPropertyAccessExpression(e) && !e.questionDotToken && this.stays(e.expression)
            && !((this.checker.getSymbolAtLocation(e.name)?.flags ?? 0) & ts.SymbolFlags.Accessor);
    }

    /** `const { x, y: up = 1 } = this.at`, a variable for each. */
    private declared(d: ts.VariableDeclaration): Piece[] {
        const pattern = d.name as ts.BindingPattern, from = d.initializer!, open = this.ends(pattern.getStart(this.file), from.getStart(this.file)), whole = this.wholeOf(pattern);
        if (whole) return [...open, ...this.list(pattern.elements.map((e, i) => ({ name: (e as ts.BindingElement).name as ts.Identifier, as: this.bare(whole[i]!) }))), ...this.ends(from.getStart(this.file), from.end)];
        if (!runsIn(pattern) && !d.type && (this.stays(from) || namesIn(pattern).length === 1 && ts.isObjectBindingPattern(pattern))) return [...open, ...this.list(this.parts(pattern, this.held(from)))];
        const name = this.name(from), rest = this.list(this.parts(pattern, this.put(name, from)));
        return [...open, ...this.put(name + (d.type ? `: ${flat(d.type.getText(this.file))}` : "") + " = ", d), ...this.bare(from), ...this.put(rest.length ? ", " : "", d), ...rest];
    }

    /** `e` for a dot after it. */
    private held(e: ts.Expression): Piece[] {
        const tight = ts.isIdentifier(e) || ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e) || ts.isCallExpression(e) || ts.isNonNullExpression(e) || ts.isParenthesizedExpression(e) || e.kind === ts.SyntaxKind.ThisKeyword;
        return tight ? this.bare(e) : [...this.put("(", e), ...this.bare(e), ...this.put(")", e)];
    }

    private list(parts: readonly Part[]): Piece[] {
        return parts.flatMap(({ name, as }, i) => [...this.put(i ? ", " : "", name), ...this.own(name.getStart(this.file), name.end), ...this.put(" = ", name), ...as]);
    }

    /** `const x = given1.x, y = given1.y; `: what a function's or a loop's lines start with, where it has `pattern` in `name`. */
    private starts(pattern: ts.BindingPattern, name: string, body: ts.Node): Piece[] {
        const parts = this.parts(pattern, this.put(name, pattern));
        return parts.length ? [...this.put(parts.some(p => this.isSet(p.name, body)) ? "let " : "const ", pattern), ...this.list(parts), ...this.put("; ", pattern)] : [];
    }

    /** Whether `body` gives the variable `name` another value. */
    private isSet(name: ts.Identifier, body: ts.Node): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        const names = (t: ts.Node): boolean => ts.isIdentifier(t)
            ? (ts.isShorthandPropertyAssignment(t.parent) ? this.checker.getShorthandAssignmentValueSymbol(t.parent) : this.checker.getSymbolAtLocation(t)) === symbol
            : !ts.isPropertyAccessExpression(t) && !ts.isElementAccessExpression(t) && !!ts.forEachChild(t, names);
        const sets = (n: ts.Node): boolean => {
            const to = ts.isBinaryExpression(n) && isAssignment(n.operatorToken.kind) ? n.left : (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n)) && isStep(n.operator) ? n.operand : null;
            return !!to && names(to) || !!ts.forEachChild(n, sets);
        };
        return sets(body);
    }

    /** Whether the lines of `body` make a variable of one of `names`, as only a loop's own lines can. */
    private makes(body: ts.Node, names: readonly ts.Identifier[]): boolean {
        return ts.isBlock(body) && body.statements.some(s => ts.isVariableStatement(s) && s.declarationList.declarations.some(d => namesIn(d.name).some(n => names.some(o => o.text === n.text))));
    }

    // ---------------------------------------------------------------------------------------------------- a function's parameters

    private canTake(p: ts.ParameterDeclaration): boolean {
        const { body } = p.parent as ts.FunctionLikeDeclaration, pattern = p.name as ts.BindingPattern;
        if (!body || p.dotDotDotToken || !this.canRead(pattern)) return false;
        // (Read where they're used, so once each time: a fallback that runs something, or a name that is set, can't be)
        return ts.isBlock(body) || !runsIn(pattern) && !namesIn(pattern).some(n => this.isSet(n, body));
    }

    /** `({ x, y }: Cell)` is `(given1: Cell)`, whose names are the first lines of its body, or are read where they're used. */
    private parameter(p: ts.ParameterDeclaration): Piece[] {
        const { body } = p.parent as ts.FunctionLikeDeclaration, name = this.name(p.name), pattern = p.name as ts.BindingPattern, start = pattern.getStart(this.file);
        this.taken.set(p, name);
        if (!ts.isBlock(body!)) for (const part of this.parts(pattern, this.put(name, pattern))) {
            this.read.set(this.checker.getSymbolAtLocation(part.name)!, part.as);
            this.names.set(part.as.map(p => p.text).join(""), part.name.text);
        }
        return [...this.own(p.getStart(this.file), start), ...this.put(name, pattern), ...this.ends(start, pattern.end), ...this.own(pattern.end, p.type?.end ?? p.questionToken?.end ?? pattern.end),
                ...p.initializer ? [...this.put(" = ", p.initializer), ...this.bare(p.initializer)] : []];
    }

    // ---------------------------------------------------------------------------------------------------- loops

    /** What a loop's one variable is, where it has one. */
    private turned(node: ts.ForOfStatement): ts.BindingPattern | null {
        const made = ts.isVariableDeclarationList(node.initializer) && node.initializer.declarations.length === 1 ? node.initializer.declarations[0]!.name : null;
        return made && !ts.isIdentifier(made) ? made : null;
    }

    private canLoop(node: ts.ForOfStatement): boolean {
        const pattern = this.turned(node);
        if (!pattern || node.awaitModifier || this.makes(node.statement, namesIn(pattern))) return false;
        if (ts.isObjectBindingPattern(pattern)) return this.canRead(pattern);
        const [, second] = pattern.elements, apart = second && ts.isBindingElement(second) && !ts.isIdentifier(second.name) ? second.name : null;
        return this.isPair(pattern) && (!apart || this.canRead(apart)) && (!!apart && this.kindOf(this.mapOf(node.expression)) === "map" || !!this.entriesOf(node.expression));
    }

    /** `[key, value]`, both or one of them. */
    private isPair(pattern: ts.ArrayBindingPattern): boolean {
        const [first] = pattern.elements;
        return pattern.elements.length <= 2 && pattern.elements.every(e => ts.isOmittedExpression(e) || !e.dotDotDotToken && !e.initializer) && !!first && (ts.isOmittedExpression(first) || ts.isIdentifier(first.name));
    }

    /** The list of `list.entries()`. */
    private entriesOf(e: ts.Expression): ts.Expression | null {
        return ts.isCallExpression(e) && !e.arguments.length && ts.isPropertyAccessExpression(e.expression) && !e.expression.questionDotToken && e.expression.name.text === "entries"
            && this.kindOf(e.expression.expression) === "list" ? e.expression.expression : null;
    }

    private mapOf(e: ts.Expression): ts.Expression {
        return ts.isCallExpression(e) && !e.arguments.length && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "entries" ? e.expression.expression : e;
    }

    private kindOf(e: ts.Expression): Each["over"] | null {
        const type = this.typeOf(e), name = type.getSymbol()?.getName() ?? "";
        return this.checker.isArrayType(type) ? "list" : /^(Readonly)?Map$/.test(name) ? "map" : /^(Readonly)?Set$/.test(name) ? "set" : null;
    }

    private loop(node: ts.ForOfStatement): Piece[] {
        const pattern = this.turned(node)!, start = node.getStart(this.file), at = pattern.getStart(this.file), list = ts.isArrayBindingPattern(pattern) ? this.entriesOf(node.expression) : null;
        if (list) { // for (const [i, unit] of this.units.entries())
            const [first, second] = pattern.elements.map(e => ts.isBindingElement(e) ? e.name : undefined);
            const value = this.oneOf(second, node.statement, pattern), count = this.countOf(first as ts.Identifier | undefined, node.statement);
            return [...count.before, ...this.own(start, at), ...value.name, ...this.ends(at, pattern.end), ...this.own(pattern.end, node.expression.getStart(this.file)), ...this.bare(list), ...this.ends(list.end, node.expression.end),
                    ...this.own(node.expression.end, node.statement.getStart(this.file)), ...this.turn(node.statement, [...count.first, ...value.first]), ...count.after];
        }
        const apart = ts.isArrayBindingPattern(pattern) ? (pattern.elements[1] as ts.BindingElement).name as ts.BindingPattern : pattern, from = apart.getStart(this.file), name = this.name(apart);
        return [...this.own(start, from), ...this.put(name, apart), ...this.ends(from, apart.end), ...this.own(apart.end, node.expression.pos), ...this.of(node.expression),
                ...this.own(node.expression.end, node.statement.getStart(this.file)), ...this.turn(node.statement, this.starts(apart, name, node.statement))];
    }

    /** The name a loop has its value by, and the lines that say `given`'s own names first: one that is set is each turn's own. */
    private oneOf(given: ts.BindingName | undefined, body: ts.Node, at: ts.Node): { name: Piece[]; first: Piece[] } {
        if (!given) return { name: this.put(this.name(at), at), first: [] };
        if (ts.isIdentifier(given) && !this.isSet(given, body)) return { name: this.own(given.getStart(this.file), given.end), first: [] };
        const name = this.name(given);
        return { name: this.put(name, given), first: ts.isIdentifier(given) ? [...this.put("let ", given), ...this.list([{ name: given, as: this.put(name, given) }]), ...this.put("; ", given)] : this.starts(given, name, body) };
    }

    /** The count of a loop's turns, `given`. */
    private countOf(given: ts.Identifier | undefined, body: ts.Node): { before: Piece[]; first: Piece[]; after: Piece[] } {
        if (!given) return { before: [], first: [], after: [] };
        const { name, first } = this.oneOf(given, body, given);
        return { before: [...this.put("{ let ", given), ...name, ...this.put(`: ${COUNT} = -1; `, given)], first: [...name, ...this.put("++; ", given), ...first], after: this.put(" }", given) };
    }

    /** `this.items.forEach((item, i) => { ... });`, where a loop does the same. */
    private eachOf(node: ts.ExpressionStatement): Each | null {
        let known = this.eachs.get(node);
        if (known === undefined) this.eachs.set(node, known = this.eachRead(node));
        return known;
    }

    private eachRead(node: ts.ExpressionStatement): Each | null {
        const call = bare(node.expression);
        if (!ts.isCallExpression(call) || call.questionDotToken || call.arguments.length !== 1 || !ts.isPropertyAccessExpression(call.expression) || call.expression.name.text !== "forEach") return null;
        const f = bare(call.arguments[0]!), list = call.expression.expression, over = this.kindOf(list), maybe = !!call.expression.questionDotToken;
        if (!over || !ts.isArrowFunction(f) && !(ts.isFunctionExpression(f) && !f.name && !f.asteriskToken && !asksItself(f.body)) || f.modifiers?.length || maybe && !this.stays(list)) return null;
        const [value, key, more] = f.parameters;
        if (more || f.parameters.some(p => p.dotDotDotToken || p.initializer || p.questionToken) || key && (over === "set" || !ts.isIdentifier(key.name))) return null;
        if (value && !ts.isIdentifier(value.name) && !this.canRead(value.name)) return null;
        // (`units.forEach(units => ...)`: the loop's own name would be the one it's over)
        const names = f.parameters.flatMap(p => namesIn(p.name)), leaves = this.leavesOf(f.body);
        if (!leaves || this.uses(list, names)) return null;
        return { over, list, maybe, body: f.body, value: value?.name, key: key?.name as ts.Identifier | undefined, leaves };
    }

    /** Whether `list` reads a variable that has one of `names`, and isn't its own (`list.filter(v => v > 1)`). */
    private uses(list: ts.Expression, names: readonly ts.Identifier[]): boolean {
        const of = (n: ts.Node): boolean => {
            if (!ts.isIdentifier(n)) return !!ts.forEachChild(n, of);
            if (ts.isPropertyAccessExpression(n.parent) && n.parent.name === n || !names.some(o => o.text === n.text)) return false;
            const made = this.checker.getSymbolAtLocation(n)?.valueDeclaration;
            return !made || !(made.pos >= list.pos && made.end <= list.end);
        };
        return of(list);
    }

    /** The returns in `body`, each of which ends the turn: null where one is in another loop, which it would go on with. */
    private leavesOf(body: ts.ConciseBody): ts.ReturnStatement[] | null {
        const found: ts.ReturnStatement[] = [];
        const look = (n: ts.Node, looped: boolean): boolean => {
            if (ts.isFunctionLike(n) || ts.isClassLike(n)) return true;
            if (ts.isReturnStatement(n)) {
                found.push(n);
                return !looped;
            }
            // (A forEach in it is one more: its returns are its own function's)
            return !ts.forEachChild(n, c => !look(c, looped || ts.isIterationStatement(n, false)));
        };
        return look(body, false) ? found : null;
    }

    private each(node: ts.ExpressionStatement, { over, list, maybe, body, value, key, leaves }: Each): Piece[] {
        const one = this.oneOf(value, body, list), count = this.countOf(over === "list" ? key : undefined, body);
        const by = over === "map" && key ? this.oneOf(key, body, key) : null;
        for (const r of leaves) this.turns.add(r);
        const turn = this.turn(body, [...count.first, ...by?.first ?? [], ...one.first]);
        for (const r of leaves) this.turns.delete(r);
        // (`{`: an `else` after it is of the `if` around it)
        return [...maybe ? [...this.put("{ if (", node), ...this.bare(list), ...this.put(" != null) ", node)] : [], ...count.before, ...this.put(by ? "for (const [" : "for (const ", node), ...by ? [...by.name, ...this.put(", ", node)] : [],
                ...one.name, ...this.put(`${by ? "]" : ""} of ${over === "list" ? NO_FURTHER : ""}`, node), ...this.bare(list), ...this.put(over === "map" && !by ? ".values()) " : ") ", node),
                ...this.ends(list.end, body.getStart(this.file)), ...turn, ...count.after, ...maybe ? this.put(" }", node) : [], ...this.ends(body.end, node.end)];
    }

    /** `return;` in a `forEach`: on with the next. What it gives is nobody's, and is worked out where it runs something. */
    private turnEnds(node: ts.ReturnStatement): Piece[] {
        const { expression: gives } = node;
        return gives && runsIn(gives) ? [...this.put("{ ", node), ...this.of(gives), ...this.put("; continue; }", node)] : [...this.put("continue;", node), ...this.ends(node.getStart(this.file), node.end)];
    }

    // ---------------------------------------------------------------------------------------------------- [a, b] = [b, a]

    private canSet(node: ts.ExpressionStatement): boolean {
        const e = bare(node.expression);
        if (!ts.isBinaryExpression(e) || e.operatorToken.kind !== ts.SyntaxKind.EqualsToken) return false;
        const { left, right } = e, place = (t: ts.Expression): boolean => ts.isIdentifier(t) || ts.isPropertyAccessExpression(t) || ts.isElementAccessExpression(t);
        if (ts.isArrayLiteralExpression(left)) {
            return left.elements.length > 0 && left.elements.every(place) && (ts.isArrayLiteralExpression(right) ? right.elements.length >= left.elements.length && !right.elements.some(x => ts.isSpreadElement(x) || ts.isOmittedExpression(x))
                : this.kindOf(right) === "list");
        }
        const type = this.typeOf(right);
        return ts.isObjectLiteralExpression(left) && left.properties.length > 0 && left.properties.every(p => ts.isPropertyAssignment(p) ? ts.isIdentifier(p.name) && place(p.initializer)
            : ts.isShorthandPropertyAssignment(p) && (!p.objectAssignmentInitializer || !this.mayBe(type, p.name.text, ts.TypeFlags.Null)));
    }

    /** Every value first, and then each in its place. */
    private sets(node: ts.ExpressionStatement): Piece[] {
        const { left, right } = bare(node.expression) as ts.BinaryExpression, type = this.typeOf(right);
        const open = [...this.put("{ ", node), ...this.ends(node.getStart(this.file), right.getStart(this.file))], close = [...this.put("}", node), ...this.ends(right.end, node.end)];
        const set = (to: ts.Expression, as: readonly Piece[]) => [...this.bare(to), ...this.put(" = ", to), ...as, ...this.put("; ", to)];
        if (ts.isArrayLiteralExpression(left) && ts.isArrayLiteralExpression(right)) {
            // (A literal is the same wherever it's written, and takes its place's type there)
            const values = right.elements.map(e => isLiteral(e) ? { as: this.bare(e), first: [] as Piece[] } : (name => ({ as: this.put(name, e), first: [...this.put(`const ${name} = `, e), ...this.bare(e), ...this.put("; ", e)] }))(this.name(e)));
            return [...open, ...values.flatMap(v => v.first), ...left.elements.flatMap((to, i) => set(to, values[i]!.as)), ...close];
        }
        const name = this.name(right), from = this.put(name, right);
        const lines = ts.isArrayLiteralExpression(left) ? left.elements.flatMap((to, i) => set(to, [...from, ...this.put(`[${i}]`, to)]))
            : (left as ts.ObjectLiteralExpression).properties.flatMap(p => {
                const field = (p.name as ts.Identifier).text, value = [...from, ...this.put(`.${field}`, p)];
                if (ts.isPropertyAssignment(p)) return set(p.initializer, value);
                const falls = (p as ts.ShorthandPropertyAssignment).objectAssignmentInitializer;
                return [...this.own(p.name!.getStart(this.file), p.name!.end), ...this.put(" = ", p), ...falls && this.mayBe(type, field, ts.TypeFlags.Undefined) ? this.or(value, falls) : value, ...this.put("; ", p)];
            });
        return [...open, ...this.put(`const ${name} = `, right), ...this.bare(right), ...this.put("; ", right), ...lines, ...close];
    }
}

function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e)) e = e.expression;
    return e;
}

function flat(text: string): string {
    return text.replace(/\/\/.*/g, "").replace(/\s+/g, " ");
}

function nameOf(e: ts.BindingElement): string {
    return ((e.propertyName ?? e.name) as ts.Identifier).text;
}

function namesIn(pattern: ts.BindingName): ts.Identifier[] {
    return ts.isIdentifier(pattern) ? [pattern] : pattern.elements.flatMap(e => ts.isOmittedExpression(e) ? [] : namesIn(e.name));
}

/** Whether `node` runs something as it's worked out, or changes a variable. */
function runsIn(node: ts.Node): boolean {
    return ts.isCallExpression(node) || ts.isNewExpression(node) || ts.isAwaitExpression(node) || writesIn(node) || !!ts.forEachChild(node, runsIn);
}

/** Whether a `function () { ... }` asks for its own `this` or `arguments`, which a loop hasn't. */
function asksItself(node: ts.Node): boolean {
    return node.kind === ts.SyntaxKind.ThisKeyword || ts.isIdentifier(node) && node.text === "arguments" || !!ts.forEachChild(node, asksItself);
}


function isAssignment(kind: ts.SyntaxKind): boolean {
    return kind >= ts.SyntaxKind.FirstAssignment && kind <= ts.SyntaxKind.LastAssignment;
}

function isStep(operator: ts.PrefixUnaryOperator): boolean {
    return operator === ts.SyntaxKind.PlusPlusToken || operator === ts.SyntaxKind.MinusMinusToken;
}

function isLiteral(e: ts.Expression): boolean {
    return ts.isNumericLiteral(e) || ts.isStringLiteralLike(e) || ts.isPrefixUnaryExpression(e) && ts.isNumericLiteral(e.operand)
        || [ts.SyntaxKind.TrueKeyword, ts.SyntaxKind.FalseKeyword, ts.SyntaxKind.NullKeyword].includes(e.kind) || ts.isIdentifier(e) && e.text === "undefined";
}
