/**
 * What a reference is in TypeScript where it names nothing, when its type doesn't say: `door!: Door` is undefined until it's
 * set, and so is every field with no value in a project that isn't strict. The match has one none for both words, so which of
 * the two it is comes from every line of the game that gives the place something: a field that no line sets to null is only
 * ever undefined, and `this.door !== undefined` asks what the match can answer.
 */
import ts from "@typescript/typescript6";
import { setByConstructor } from "./always.js";
import { noneIn, nothing, type None } from "./maybe.js";

type Word = "null" | "undefined";

/** Where a value may come from: a place, by its declaration, what a function gives, or a list, a Map or another's code. */
type Source = { readonly place: ts.Node } | { readonly gives: ts.Node } | typeof ELSEWHERE;
const ELSEWHERE = "elsewhere";

interface Flow {
    readonly words: Set<Word>;
    readonly from: Set<Flow>;
    /** What may have no value, and is given as what always has one: `this.names[i]!`. */
    readonly unsaid: ts.Expression[];
    /** The place it is of. */
    readonly at?: ts.Node;
}

export class Nones {
    private readonly places = new Map<ts.Node, Flow>();
    private readonly given = new Map<ts.Node, Flow>();
    private readonly elsewhere: Flow = flowOf();
    private readonly strict: boolean;
    /** The lines that ask for one of the two alone: `=== undefined`. */
    private readonly asked: { readonly word: Word; readonly of: Flow }[] = [];
    /** All that what is asked for a word may have come from, by the word. */
    private readonly asksOf = new Map<Word, ReadonlySet<Flow>>();
    private isRead = false;
    /** Whether any file has the word `undefined`. */
    private says: boolean | undefined;

    /** `sources`: every file of the project's own. */
    constructor(private readonly checker: ts.TypeChecker, private readonly sources: readonly ts.SourceFile[], options: ts.CompilerOptions) {
        this.strict = options.strictNullChecks ?? options.strict ?? false;
    }

    /** What `node` is where it has no value: null where no line leaves it without one. */
    of(node: ts.Expression): None | null {
        this.readAll();
        const to = flowOf();
        this.flow(to, node);
        return this.wordOf(to);
    }

    /** What `node` may be that its type doesn't say: undefined, of `name` after `const name: string = this.names[i]!`. */
    unsaid(node: ts.Expression): "null" | "undefined" | null {
        while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
        if (ts.isElementAccessExpression(node)) return null; // (Asked itself)
        this.readAll();
        const first = flowOf(), seen = new Set([first]);
        this.flow(first, node);
        for (const of of seen) {
            for (const e of of.unsaid) {
                const none = noneIn(this.checker.getTypeAtLocation(e)) ?? (ts.isElementAccessExpression(e) && this.checker.isArrayType(this.checker.getTypeAtLocation(e.expression)) ? "undefined" : null);
                if (none) return none === "null" ? none : "undefined";
            }
            // (A place whose type says it is asked before it's given on. What a list has comes from all over)
            for (const from of of.from) if (from !== this.elsewhere && !(from.at && !ts.isFunctionLike(from.at) && noneIn(this.checker.getTypeAtLocation(from.at)))) seen.add(from);
        }
        return null;
    }

    /** Whether the page has to read the field `place` as undefined where it names nothing: some line asks for that, and none for null. */
    onPage(place: ts.Node): boolean {
        this.says ??= this.sources.some(f => f.text.includes("undefined"));
        if (!this.says) return false;
        this.readAll();
        const to = this.at({ place });
        return this.isAsked("undefined", to) && !this.isAsked("null", to) && this.wordOf(to) === "undefined";
    }

    /** Whether some line asks for `word` alone of what may have come from `flow`. */
    private isAsked(word: Word, flow: Flow): boolean {
        let asks = this.asksOf.get(word);
        if (!asks) this.asksOf.set(word, asks = behind(...this.asked.filter(a => a.word === word).map(a => a.of)));
        return asks.has(flow);
    }

    private readAll(): void {
        if (this.isRead) return;
        this.isRead = true;
        for (const file of this.sources) this.read(file);
    }

    /** ...of one whose type says nothing. */
    private wordOf(flow: Flow): None | null {
        const words = new Set([...behind(flow)].flatMap(f => [...f.words]));
        if (this.strict) words.delete("null"); // (Its type would say)
        return words.size === 2 ? "either" : [...words][0] ?? null;
    }

    private at(source: Source): Flow {
        if (source === ELSEWHERE) return this.elsewhere;
        const [of, key] = "place" in source ? [this.places, source.place] : [this.given, source.gives];
        let flow = of.get(key);
        if (!flow) of.set(key, flow = flowOf(key));
        return flow;
    }

    // ---------------------------------------------------------------------------------------------------- every line that gives a place something

    private read(node: ts.Node): void {
        if (ts.isVariableDeclaration(node) && ts.isIdentifier(node.name)) this.variable(node);
        else if (ts.isBindingElement(node)) this.taken(node);
        else if (ts.isPropertyDeclaration(node) || ts.isPropertySignature(node)) this.field(node);
        else if (ts.isParameter(node)) this.parameter(node);
        else if (ts.isBinaryExpression(node) && [ts.SyntaxKind.EqualsToken, ts.SyntaxKind.QuestionQuestionEqualsToken, ts.SyntaxKind.BarBarEqualsToken, ts.SyntaxKind.AmpersandAmpersandEqualsToken].includes(node.operatorToken.kind)) {
            const place = this.declarationOf(node.left);
            this.flow(this.at(place ? { place } : ELSEWHERE), node.right);
        } else if (ts.isBinaryExpression(node) && [ts.SyntaxKind.EqualsEqualsEqualsToken, ts.SyntaxKind.ExclamationEqualsEqualsToken].includes(node.operatorToken.kind)) this.asks(node);
        else if (ts.isArrayLiteralExpression(node)) for (const e of node.elements) this.flow(this.elsewhere, e);
        else if (ts.isPropertyAssignment(node) || ts.isShorthandPropertyAssignment(node)) this.written(node);
        else if (ts.isCallExpression(node) || ts.isNewExpression(node)) this.call(node);
        else if (ts.isReturnStatement(node)) {
            const of = ts.findAncestor(node, ts.isFunctionLike);
            if (of && node.expression) this.flow(this.at({ gives: of }), node.expression);
            else if (of) this.at({ gives: of }).words.add("undefined");
        } else if (ts.isYieldExpression(node) && node.expression) this.flow(this.elsewhere, node.expression);
        if (ts.isFunctionLike(node)) this.function(node);
        if (ts.isClassLike(node)) this.inherited(node);
        ts.forEachChild(node, n => this.read(n));
    }

    /** `unit === undefined`, `typeof unit === "undefined"`, `null !== unit` */
    private asks(node: ts.BinaryExpression): void {
        for (const [one, other] of [[node.left, node.right], [node.right, node.left]] as const) {
            const word = nothing(one) ?? (ts.isTypeOfExpression(other) && ts.isStringLiteralLike(one) && one.text === "undefined" ? "undefined" : null);
            if (!word) continue;
            const of = flowOf();
            this.flow(of, ts.isTypeOfExpression(other) ? other.expression : other);
            this.asked.push({ word, of });
        }
    }

    private variable(node: ts.VariableDeclaration): void {
        const to = this.at({ place: node }), around = node.parent.parent;
        if (node.initializer) this.flow(to, node.initializer);
        else if (ts.isForOfStatement(around)) to.from.add(this.elsewhere);
        else if (!ts.isForInStatement(around)) to.words.add("undefined");
    }

    /** `const { door } = this` */
    private taken(node: ts.BindingElement): void {
        if (!ts.isIdentifier(node.name)) return;
        const to = this.at({ place: node }), name = node.propertyName ?? node.name;
        const of = ts.isObjectBindingPattern(node.parent) && ts.isIdentifier(name) ? this.checker.getTypeAtLocation(node.parent).getProperty(name.text)?.declarations?.[0] : undefined;
        to.from.add(this.at(of ? { place: of } : ELSEWHERE));
        if (node.initializer) this.flow(to, node.initializer);
        else if (!of) to.words.add("undefined");
    }

    private field(node: ts.PropertyDeclaration | ts.PropertySignature): void {
        const to = this.at({ place: node }), start = ts.isPropertyDeclaration(node) ? node.initializer : undefined;
        if (start) this.flow(to, start);
        else if (node.questionToken || ts.isPropertyDeclaration(node) && !setByConstructor(this.checker, node) && !(ts.getCombinedModifierFlags(node) & (ts.ModifierFlags.Abstract | ts.ModifierFlags.Ambient))) to.words.add("undefined");
    }

    private parameter(node: ts.ParameterDeclaration): void {
        const to = this.at({ place: node });
        if (node.initializer) this.flow(to, node.initializer);
        // (What a function that is handed on gets is the other's to say, such as each of a list)
        const of = node.parent;
        if (ts.isArrowFunction(of) || ts.isFunctionExpression(of)) to.from.add(this.elsewhere);
    }

    /** `{ door: null }`: of the type that is wanted there, such as what `Hall.spawn` takes. */
    private written(node: ts.PropertyAssignment | ts.ShorthandPropertyAssignment): void {
        const wanted = this.checker.getContextualType(node.parent), of = ts.isIdentifier(node.name) ? wanted && this.checker.getNonNullableType(wanted).getProperty(node.name.text)?.declarations?.[0] : undefined;
        const its = this.at({ place: node });
        if (ts.isPropertyAssignment(node)) this.flow(its, node.initializer);
        else {
            const from = this.checker.getShorthandAssignmentValueSymbol(node)?.declarations?.[0];
            its.from.add(this.at(from ? { place: from } : ELSEWHERE));
        }
        if (of !== node) this.at(of ? { place: of } : ELSEWHERE).from.add(its);
    }

    /** What a call hands on: each argument to its parameter, where the function is the game's own. */
    private call(node: ts.CallExpression | ts.NewExpression): void {
        const of = this.ownOf(node), args = node.arguments ?? [];
        const params = of?.parameters.filter(p => !(ts.isIdentifier(p.name) && p.name.text === "this"));
        args.forEach((arg, i) => {
            const param = params?.[i], isRest = param?.dotDotDotToken || ts.isSpreadElement(arg) || args.slice(0, i).some(ts.isSpreadElement);
            this.flow(this.at(param && !isRest ? { place: param } : ELSEWHERE), arg);
        });
        params?.slice(args.length).forEach(p => {
            if (!p.initializer && !p.dotDotDotToken) this.at({ place: p }).words.add("undefined");
        });
    }

    private function(node: ts.SignatureDeclaration): void {
        const body = (node as ts.FunctionLikeDeclaration).body;
        if (!body) return;
        const to = this.at({ gives: node });
        if (!ts.isBlock(body)) this.flow(to, body);
        else if (!ends(body.statements.at(-1))) to.words.add("undefined");
        // constructor(public door: Door): a field too
        for (const p of node.parameters) {
            if (ts.isIdentifier(p.name) && ts.isParameterPropertyDeclaration(p, node)) for (const s of this.checker.getSymbolsOfParameterPropertyDeclaration(p, p.name.text)) for (const d of s.declarations ?? []) if (d !== p) this.at({ place: d }).from.add(this.at({ place: p }));
        }
    }

    /** A member is what each class above it, and each interface it implements, has by that name. */
    private inherited(node: ts.ClassLikeDeclaration): void {
        const above = (node.heritageClauses ?? []).flatMap(h => h.types).map(t => this.checker.getTypeAtLocation(t));
        for (const member of above.length ? node.members : []) {
            const name = member.name && ts.isIdentifier(member.name) ? member.name.text : null;
            if (name !== null) for (const of of above) for (const other of of.getProperty(name)?.declarations ?? []) {
                this.asOne(this.at({ place: member }), this.at({ place: other }));
                if (!ts.isFunctionLike(member) || !ts.isFunctionLike(other)) continue;
                this.asOne(this.at({ gives: member }), this.at({ gives: other }));
                member.parameters.forEach((p, i) => {
                    if (other.parameters[i]) this.asOne(this.at({ place: p }), this.at({ place: other.parameters[i]! }));
                });
            }
        }
    }

    private asOne(a: Flow, b: Flow): void {
        a.from.add(b);
        b.from.add(a);
    }

    // ---------------------------------------------------------------------------------------------------- what a value may be

    /** Whatever `node` may be without a value, to `to`. */
    private flow(to: Flow, node: ts.Expression): void {
        if (ts.isNonNullExpression(node) || ts.isAsExpression(node)) to.unsaid.push(node.expression);
        if (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node) || ts.isNonNullExpression(node) || ts.isAwaitExpression(node) || ts.isSpreadElement(node)) return this.flow(to, node.expression);
        if (node.kind === ts.SyntaxKind.NullKeyword) return void to.words.add("null");
        if (ts.isVoidExpression(node) || ts.isIdentifier(node) && node.text === "undefined") return void to.words.add("undefined");
        if (ts.isConditionalExpression(node)) return [node.whenTrue, node.whenFalse].forEach(e => this.flow(to, e));
        if (ts.isBinaryExpression(node)) {
            if (node.operatorToken.kind === ts.SyntaxKind.AmpersandAmpersandToken) this.flow(to, node.left);
            return this.flow(to, node.right); // (of `a ?? b`, `a || b`, `a = b`: the first is there where it's what is given)
        }
        if (ts.isOptionalChain(node)) to.words.add("undefined");
        if (ts.isElementAccessExpression(node)) {
            to.words.add("undefined");
            to.unsaid.push(node);
            return void to.from.add(this.elsewhere);
        }
        if (ts.isCallExpression(node)) return this.gives(to, node);
        if (!ts.isIdentifier(node) && !ts.isPropertyAccessExpression(node)) return;
        const of = this.declarationOf(node);
        if (!of) {
            // (Of a type that says nothing, such as any)
            if (!this.strict) for (const word of ["null", "undefined"] as const) to.words.add(word);
        } else if (of.getSourceFile().isDeclarationFile) this.said(to, (of as ts.PropertySignature).type);
        else to.from.add(this.at(ts.isGetAccessor(of) ? { gives: of } : { place: of }));
    }

    private gives(to: Flow, node: ts.CallExpression): void {
        const own = this.ownOf(node);
        if (own) return void to.from.add(this.at({ gives: own }));
        const of = this.checker.getResolvedSignature(node)?.getDeclaration();
        if (of?.type) this.said(to, of.type);
        to.from.add(this.elsewhere); // (`list.find(...)` gives one of the list)
    }

    /** What a library's type has beside its value: `find(...): T | undefined`. */
    private said(to: Flow, type: ts.TypeNode | undefined): void {
        for (const word of ["null", "undefined"] as const) if (type && new RegExp(`\\b${word}\\b`).test(type.getText())) to.words.add(word);
    }

    /** The function of the game's own that a call runs. */
    private ownOf(node: ts.CallExpression | ts.NewExpression): ts.SignatureDeclaration | null {
        const of = this.checker.getResolvedSignature(node)?.getDeclaration();
        return of && !of.getSourceFile().isDeclarationFile && !ts.isFunctionTypeNode(of) && !ts.isJSDocSignature(of) ? of : null;
    }

    private declarationOf(node: ts.Expression): ts.Node | null {
        while (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
        if (!ts.isIdentifier(node) && !ts.isPropertyAccessExpression(node)) return null;
        let symbol = this.checker.getSymbolAtLocation(ts.isIdentifier(node) ? node : node.name);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        return symbol?.valueDeclaration ?? symbol?.declarations?.[0] ?? null;
    }
}

function flowOf(at?: ts.Node): Flow {
    return { words: new Set(), from: new Set(), unsaid: [], ...(at ? { at } : {}) };
}

/** `flows`, and all that they may have come from. */
function behind(...flows: readonly Flow[]): Set<Flow> {
    const seen = new Set<Flow>(flows);
    for (const of of seen) for (const from of of.from) seen.add(from);
    return seen;
}

/** Whether a function's last line gives something, or stops it. */
function ends(last: ts.Statement | undefined): boolean {
    if (!last) return false;
    if (ts.isReturnStatement(last) || ts.isThrowStatement(last)) return true;
    if (ts.isBlock(last)) return ends(last.statements.at(-1));
    return ts.isIfStatement(last) && ends(last.thenStatement) && !!last.elseStatement && ends(last.elseStatement);
}
