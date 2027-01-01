// Whether a line of the project changes an object that has a name outside the classes: `const STEPS = [4, 6]`. TypeScript has one object by
// however many names and in however many places, so it's followed into each: a variable, a parameter, a page class's field, a list or an object
// that it's put in, what a function gives. `At` is the way to it from there: "steps" for { steps: STEPS }, and nothing for itself.

import ts from "@typescript/typescript6";
import { ownName } from "./classes.js";

/** From what a name has to an object in it, or to a part of one: each step a field's name, or null for any place in a list. */
export type At = readonly (string | null)[];

/** An object that is followed: `at` is the way to it from what is looked at, and `into` that from the constant, of which it's a part. */
interface Way {
    readonly at: At;
    readonly into: At;
}

/** The methods that change the list, Map or Set they're called on. */
export const CHANGES: ReadonlySet<string> = new Set(["push", "pop", "shift", "unshift", "splice", "sort", "reverse", "fill", "copyWithin", "set", "add", "delete", "clear"]);
/** ...those of them that put what they're given in it, and those that give it back. */
const PUTS = new Set(["push", "unshift", "splice", "fill", "set", "add"]);
const SAME = new Set(["sort", "reverse", "fill", "copyWithin", "set", "add"]);
/** The methods that give a new list, of the same elements. */
const NEW = new Set(["slice", "filter", "concat", "map", "flatMap", "toSorted", "toReversed", "with", "toSpliced", "values", "splice"]);
/** Those that call a function with each element, by where in that function's parameters the element is. */
const EACH: Readonly<Record<string, number>> = { forEach: 0, map: 0, filter: 0, find: 0, findIndex: 0, findLast: 0, some: 0, every: 0, flatMap: 0, reduce: 1, reduceRight: 1 };
/** What of the language's own changes the object it's given first. */
const CHANGE = /^(?:Reflect\.(?:set|deleteProperty|defineProperty|setPrototypeOf)|Object\.(?:assign|defineProperty|defineProperties|setPrototypeOf))$/;
const MEMBER = ts.SymbolFlags.Property | ts.SymbolFlags.Accessor;
/** An object in more others than this is followed no further: `list.push(list)`. */
const DEEPEST = 6;
/** ...and of what is deeper in the constant than this, only what it's in is known. */
const PART = 4;

/** A name where it's written, or a field that `const { list } = this` takes by it. */
type Use = ts.Identifier | ts.PrivateIdentifier | ts.BindingElement;

/** What the lines of the project have, looked for once: a name's uses are asked for once for each object. */
interface Index {
    /** The uses of each name in each file, in the order they're written, but for those in types, imports and exports. */
    readonly uses: ReadonlyMap<string, ReadonlyMap<ts.SourceFile, readonly Use[]>>;
    /** What a file calls something that it imports: `import { SPEED as FAST }`, `import config from "./config"`. */
    readonly called: ReadonlyMap<ts.Symbol, ReadonlyMap<ts.SourceFile, ReadonlySet<string>>>;
    /** The methods and the functions in fields of each name. */
    readonly methods: ReadonlyMap<string, readonly { readonly of: ts.Node; readonly by: ts.SignatureDeclaration }[]>;
    /** The files that export names in a list, `export { SPEED }`, or have no export at all, whose names are every file's. */
    readonly open: ReadonlySet<ts.SourceFile>;
}

export class Changes {
    private indexed: Index | null = null;
    private readonly files: ReadonlySet<ts.SourceFile>;
    private readonly like = new Map<ts.Node, readonly ts.SignatureDeclaration[]>();
    private readonly seen = new Map<ts.Symbol, Set<string>>();
    private readonly found = new Map<string, At>();
    /** Whether the match's own code is followed all the way too. */
    private everywhere = false;

    /** `simulates`: whether a class is the match's, in which `Sharing` finds what an object is put in. */
    constructor(private readonly checker: ts.TypeChecker, private readonly sources: readonly ts.SourceFile[], private readonly simulates: (cls: ts.ClassDeclaration) => boolean) {
        this.files = new Set(sources);
    }

    /**
     * What a line changes of the object that `symbol` has: ["volume"] for `SETTINGS.volume = 1`, and [] where it's given another one. What
     * the match's code puts in a field or in a list is `Sharing`'s to find, unless it's looked for `everywhere`.
     */
    of(symbol: ts.Symbol, everywhere = false): readonly At[] {
        this.seen.clear();
        this.found.clear();
        this.everywhere = everywhere;
        this.by(symbol, { at: [], into: [] }, true);
        return [...this.found.values()];
    }

    private hit(into: At): void {
        this.found.set(JSON.stringify(into), into);
    }

    /** Whether a value of `type` is an object that a line can change: not a text or a number, and not a Vec3, which never changes. */
    holds(type: ts.Type): boolean {
        type = this.checker.getNonNullableType(type);
        if (type.isUnion()) return type.types.some(t => this.holds(t));
        return !!(type.flags & (ts.TypeFlags.Object | ts.TypeFlags.Any | ts.TypeFlags.Unknown | ts.TypeFlags.TypeParameter | ts.TypeFlags.Intersection))
            && !/^(?:Vec2|Vec3|Quat|Int3)$/.test(ownName(this.checker, type.getSymbol()) ?? "");
    }

    // ---------------------------------------------------------------------------------------------------- by a name

    /** ...by each use of the name `symbol`. `itself`: it's the object's own name, so another value for it is a change too. */
    private by(symbol: ts.Symbol | undefined, way: Way, itself = false): void {
        const key = JSON.stringify(way), seen = symbol && (this.seen.get(symbol) ?? new Set());
        if (!symbol || !seen || seen.has(key) || way.at.length > DEEPEST || this.isMatchs(symbol)) return;
        this.seen.set(symbol, seen.add(key));
        for (const n of this.usesOf(symbol)) {
            if (ts.isBindingElement(n)) {
                if (this.isTaken(n, symbol)) this.named(n.name, way); // const { list } = this;
            } else if (n.parent !== symbol.valueDeclaration && this.is(n, symbol)) {
                const use = ts.isPropertyAccessExpression(n.parent) && n.parent.name === n ? n.parent : n as ts.Identifier;
                if (itself || !isGiven(use)) this.at(use, way); // (One that is given another object from there on changes none)
            }
        }
    }

    private get index(): Index {
        return this.indexed ??= this.made();
    }

    private made(): Index {
        const uses = new Map<string, Map<ts.SourceFile, Use[]>>(), called = new Map<ts.Symbol, Map<ts.SourceFile, Set<string>>>(), methods = new Map<string, { of: ts.Node; by: ts.SignatureDeclaration }[]>(), open = new Set<ts.SourceFile>();
        for (const file of this.sources) {
            if (!ts.isExternalModule(file)) open.add(file);
            const use = (name: string, n: Use): void => {
                const files = uses.get(name) ?? new Map<ts.SourceFile, Use[]>(), had = files.get(file);
                if (had) had.push(n);
                else uses.set(name, files.set(file, [n]));
            };
            const visit = (n: ts.Node): void => {
                if (ts.isExportAssignment(n) || ts.isExportDeclaration(n)) open.add(file);
                if (ts.isTypeNode(n) || ts.isImportDeclaration(n) || ts.isExportDeclaration(n)) return;
                if (ts.isBindingElement(n) && ts.isObjectBindingPattern(n.parent)) use((n.propertyName ?? n.name).getText(), n);
                if (ts.isIdentifier(n) || ts.isPrivateIdentifier(n)) return use(n.text, n);
                const by = ts.isMethodDeclaration(n) ? n : (ts.isPropertyDeclaration(n) || ts.isPropertyAssignment(n)) && n.initializer && ts.isArrowFunction(n.initializer) ? n.initializer : null;
                if (by) {
                    const name = (n as ts.MethodDeclaration).name.getText();
                    methods.set(name, [...methods.get(name) ?? [], { of: n, by }]);
                }
                ts.forEachChild(n, visit);
            };
            visit(file);
            for (const line of file.statements) {
                const clause = ts.isImportDeclaration(line) ? line.importClause : undefined, named = clause?.namedBindings;
                for (const name of [clause?.name, ...named && ts.isNamedImports(named) ? named.elements.map(e => e.name) : []]) {
                    const at = name && this.checker.getSymbolAtLocation(name);
                    if (!at || !(at.flags & ts.SymbolFlags.Alias)) continue;
                    const to = this.checker.getAliasedSymbol(at), files = called.get(to) ?? new Map<ts.SourceFile, Set<string>>();
                    called.set(to, files.set(file, (files.get(file) ?? new Set()).add(name.text)));
                }
            }
        }
        return { uses, called, methods, open };
    }

    /** Where `symbol` may be named: by its own name, and by what a file calls it. A name that a file keeps to itself is in no other. */
    private *usesOf(symbol: ts.Symbol): Generator<Use> {
        const { uses, called, open } = this.index, own = ownNameOf(symbol), had = uses.get(own), others = called.get(symbol), node = symbol.valueDeclaration, home = node?.getSourceFile();
        const isKept = !!node && !!home && !others && !open.has(home) && (ts.isVariableDeclaration(node) || ts.isBindingElement(node) || ts.isFunctionDeclaration(node) || ts.isParameter(node) && !(symbol.flags & MEMBER)) && !isExported(node);
        if (isKept || !others) {
            for (const [file, all] of had ?? []) if (!isKept || file === home) yield* all;
            return;
        }
        for (const file of this.sources) {
            const names = [...new Set([own, ...others.get(file) ?? []])].flatMap(name => uses.get(name)?.get(file) ?? []);
            yield* others.has(file) ? names.sort((a, b) => a.pos - b.pos || b.end - a.end) : names;
        }
    }

    private is(n: ts.Identifier | ts.PrivateIdentifier, symbol: ts.Symbol): boolean {
        let at = ts.isShorthandPropertyAssignment(n.parent) ? this.checker.getShorthandAssignmentValueSymbol(n.parent) : this.checker.getSymbolAtLocation(n);
        if (at && at.flags & ts.SymbolFlags.Alias) at = this.checker.getAliasedSymbol(at);
        return this.maySay(at, symbol);
    }

    /** Whether the destructured `e` takes the field `symbol`. */
    private isTaken(e: ts.BindingElement, symbol: ts.Symbol): boolean {
        const name = e.propertyName ?? e.name;
        return ts.isIdentifier(name) && this.maySay(this.checker.getTypeAtLocation(e.parent).getProperty(name.text), symbol);
    }

    /** Whether the name `as` may be the member or the variable `symbol`: an interface's `list` is that of each class that can be given for it. */
    private maySay(as: ts.Symbol | undefined, symbol: ts.Symbol): boolean {
        return isOne(as, symbol) || !!as?.valueDeclaration && !!symbol.valueDeclaration && !!(as.flags & MEMBER) && !!(symbol.flags & MEMBER) && this.fits(symbol.valueDeclaration, as.valueDeclaration);
    }

    /** ...by what the names in `name` are given: a variable's, a parameter's, those of `{ size, speed }`. */
    private named(name: ts.BindingName, way: Way): void {
        if (ts.isIdentifier(name)) {
            if (this.holds(this.checker.getTypeAtLocation(name))) this.by(this.checker.getSymbolAtLocation(name), way);
            return;
        }
        for (const e of name.elements) {
            if (!ts.isBindingElement(e)) continue;
            if (e.dotDotDotToken) {
                const others = new Set(name.elements.map(o => ts.isBindingElement(o) && o !== e && ts.isObjectBindingPattern(name) ? keyOf(o.propertyName ?? o.name) : null));
                for (const to of this.copies(this.checker.getTypeAtLocation(name), way, others)) this.named(e.name, to);
                continue;
            }
            const to = stepIn(way, ts.isArrayBindingPattern(name) ? null : keyOf(e.propertyName ?? e.name));
            if (to) this.named(e.name, to);
        }
    }

    /** Where what is in an object or a list of `type` is in a new one of the same things: `{ ...RULES }` has none of RULES itself. `without`: the names it has others for. */
    private copies(type: ts.Type, way: Way, without: ReadonlySet<string | null> = new Set()): readonly Way[] {
        if (way.at.length) return typeof way.at[0] === "string" && without.has(way.at[0]) ? [] : [way];
        const names = this.namesOf(type);
        return names ? names.filter(name => !without.has(name)).map(name => part(way, name)) : [part(way, null)];
    }

    /** The names of what an object of `type` has. Null for a list, and where TypeScript can't say. */
    private namesOf(type: ts.Type): readonly string[] | null {
        type = this.checker.getNonNullableType(type);
        const names = type.getProperties().map(p => p.name);
        return !names.length || type.isUnion() || this.checker.isArrayType(type) || this.checker.isTupleType(type) || this.checker.getIndexInfosOfType(type).length ? null : names;
    }

    // ---------------------------------------------------------------------------------------------------- by an expression

    /** ...by what is done with `e`, in which the object is `way.at`. */
    private at(e: ts.Expression, way: Way): void {
        for (;;) {
            const up = e.parent, typed = this.checker.getTypeAtLocation(e);
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up) || ts.isTypeAssertionExpression(up) || ts.isAwaitExpression(up)) {
                e = up;
                continue;
            }
            if (isGiven(e)) return way.at.length ? undefined : this.hit(way.into);
            if (!this.holds(typed)) return;
            if ((ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) && up.expression === e) {
                const call = ts.isCallExpression(up.parent) && up.parent.expression === up ? up.parent : null;
                const next = call ? this.method(call, ts.isPropertyAccessExpression(up) ? up.name.text : "", way) : stepIn(way, stepOf(up));
                if (!next || !call && way.at.length === 1 && isGiven(outer(up))) return; // (Another object in its place)
                [e, way] = [call ?? up, next];
            } else if (ts.isBinaryExpression(up) && /^(?:\|\||&&|\?\?|,)$/.test(up.operatorToken.getText()) || ts.isConditionalExpression(up) && up.condition !== e) e = up;
            else if ((ts.isVariableDeclaration(up) || ts.isParameter(up) || ts.isBindingElement(up)) && up.initializer === e) return this.named(up.name, way);
            else if (ts.isForOfStatement(up) && up.expression === e) {
                const one = stepIn(way, null)!;
                return ts.isVariableDeclarationList(up.initializer) ? this.named(up.initializer.declarations[0]!.name, one) : this.put(up.initializer, one);
            } else if ((ts.isCallExpression(up) || ts.isNewExpression(up)) && up.arguments?.includes(e)) {
                const next = this.given(up, up.arguments.indexOf(e), e, way);
                if (!next) return;
                [e, way] = [up, next];
            } else if (ts.isReturnStatement(up) || ts.isArrowFunction(up)) return this.result(up, e, way);
            else if (this.inMatch(e)) return ts.isBinaryExpression(up) && up.right === e && isPut(up) && ts.isIdentifier(bare(up.left)) ? this.put(up.left, way) : undefined; // (Sharing finds these)
            else if (ts.isPropertyDeclaration(up) && up.initializer === e) return this.by(this.checker.getSymbolAtLocation(up.name), way);
            else if (ts.isBinaryExpression(up) && up.right === e && isPut(up)) {
                this.put(up.left, way);
                e = up;
            } else if (ts.isArrayLiteralExpression(up)) [e, way] = [up, within(way, null)];
            else if (ts.isPropertyAssignment(up) || ts.isShorthandPropertyAssignment(up)) [e, way] = [up.parent, within(way, keyOf(up.name))];
            else if (ts.isSpreadAssignment(up)) { // { ...RULES, gaps: [] }: all that RULES has but what is written after it
                const all = up.parent.properties, after = new Set(all.slice(all.indexOf(up) + 1).map(p => p.name && keyOf(p.name) || null));
                for (const to of this.copies(typed, way, after)) this.at(up.parent, to);
                return;
            } else if (ts.isSpreadElement(up)) {
                if (ts.isArrayLiteralExpression(up.parent)) [e, way] = [up.parent, copied(way)];
                else if (ts.isCallExpression(up.parent) || ts.isNewExpression(up.parent)) { // add(...STEPS)
                    const next = this.given(up.parent, up.parent.arguments!.indexOf(up), up, stepIn(way, null)!);
                    if (!next) return;
                    [e, way] = [up.parent, next];
                } else return;
            } else return;
        }
    }

    /** ...by a method called on it, or where the object is in what the method gives. */
    private method(call: ts.CallExpression, name: string, way: Way): Way | null {
        if (!way.at.length && CHANGES.has(name)) {
            this.hit(way.into);
            return null;
        }
        const each = EACH[name], by = each === undefined ? null : this.functionOf(call.arguments[0]), one = stepIn(way, null)!;
        for (const [param, to] of by ? [[by.parameters[each!], one], [by.parameters[each! + 2], way]] as const : []) if (param) this.named(param.name, to);
        if (/^(?:map|flatMap)$/.test(name) && by && bare(call.arguments[0]!) === by) return null; // (What its function gives: `result`)
        return NEW.has(name) ? copied(way) : name === "entries" ? within(copied(way), null) : SAME.has(name) ? way : one;
    }

    /** ...by a place that is given it: `this.steps = STEPS`, `all[2] = STEPS`. */
    private put(to: ts.Expression, way: Way): void {
        to = bare(to);
        if (ts.isIdentifier(to)) return this.by(this.checker.getSymbolAtLocation(to), way);
        if (ts.isPropertyAccessExpression(to)) return this.by(this.checker.getSymbolAtLocation(to.name), way);
        if (ts.isElementAccessExpression(to)) {
            const key = stepOf(to), field = key === null ? undefined : this.checker.getTypeAtLocation(to.expression).getProperty(key);
            return field ? this.by(field, way) : this.put(to.expression, within(way, key));
        }
        const from = ts.isCallExpression(to) && ts.isPropertyAccessExpression(to.expression) ? to.expression : null;
        if (from && !CHANGES.has(from.name.text)) this.put(from.expression, within(way, null)); // this.byName.get("a")!.push(STEPS)
    }

    /** ...by what a call does with what it's given at `n`, or where the object is in what it gives. */
    private given(call: ts.CallExpression | ts.NewExpression, n: number, given: ts.Expression, way: Way): Way | null {
        const declared = this.checker.getResolvedSignature(call)?.declaration;
        const all = !declared || !this.files.has(declared.getSourceFile()) ? []
            : ts.isMethodDeclaration(declared) || ts.isMethodSignature(declared) || ts.isPropertySignature(declared.parent) ? [declared, ...this.methodsLike(declared)] : [declared];
        if (all.some(f => (f as ts.FunctionLikeDeclaration).body)) {
            for (const { parameters } of all) {
                const param = parameters[n] ?? (parameters.at(-1) as ts.ParameterDeclaration | undefined);
                if (!param || !ts.isParameter(param) || !parameters[n] && !param.dotDotDotToken) continue;
                const to = param.dotDotDotToken ? within(way, null) : way;
                this.named(param.name, to);
                if (ts.isParameterPropertyDeclaration(param, param.parent) && ts.isIdentifier(param.name)) {
                    this.by(this.checker.getSymbolsOfParameterPropertyDeclaration(param, param.name.text).find(s => s.flags & ts.SymbolFlags.Property), to);
                }
            }
            return null;
        }
        const name = call.expression.getText().replace(/\s+/g, ""), last = name.slice(name.lastIndexOf(".") + 1), on = ts.isPropertyAccessExpression(call.expression) ? call.expression.expression : null;
        const args = call.arguments ?? [], type = this.checker.getTypeAtLocation(given), one = stepIn(way, null)!;
        if (CHANGE.test(name)) {
            if (n === 0) {
                if (!way.at.length) for (const key of this.changedBy(name, args)) this.hit(part(way, key).into);
                return way;
            }
            if (name === "Object.assign" && !this.inMatch(call)) {
                for (const to of this.copies(type, way)) {
                    this.put(args[0]!, to);
                    this.at(call, to);
                }
            }
            return null;
        }
        if (/^(?:Object\.(?:values|entries|freeze|seal)|Array\.(?:from|of))$/.test(name)) {
            return last === "freeze" || last === "seal" ? way : last === "of" ? within(way, null) : last === "from" ? copied(way) : last === "values" ? within(one, null) : within(within(one, null), null);
        }
        if (ts.isNewExpression(call) && /^(?:Weak)?(?:Map|Set)$/.test(name)) return name.endsWith("Set") ? copied(way) : within(stepIn(one, null)!, null);
        if (on && PUTS.has(last) && this.holds(this.checker.getTypeAtLocation(on))) {
            if (!this.inMatch(call)) this.put(on, within(way, null));
            return null;
        }
        if (on && last === "concat") return copied(way);
        if (on && (last === "reduce" || last === "reduceRight") && n === 1) {
            const first = this.functionOf(args[0])?.parameters[0];
            if (first) this.named(first.name, way);
            return way;
        }
        // gui.add(CONFIG, "speed"): a panel that sets a part of it by its name
        const has = this.checker.getNonNullableType(type);
        if (!way.at.length && !name.startsWith("Object.")) for (const a of args) if (a !== given && ts.isStringLiteralLike(a) && has.getProperty(a.text)) this.hit(part(way, a.text).into);
        return null;
    }

    /** What `Reflect.set(RULES, "lives", 4)` and the others of `CHANGE` change of what they're given first. Null for what isn't known. */
    private changedBy(name: string, [, by]: readonly ts.Expression[]): readonly (string | null)[] {
        if (!by) return [];
        if (!/\.(?:assign|defineProperties)$/.test(name)) return [ts.isStringLiteralLike(by) ? by.text : null];
        const all = (by.parent as ts.CallExpression).arguments.slice(1).map(a => ts.isSpreadElement(a) ? null : this.namesOf(this.checker.getTypeAtLocation(a)));
        return all.every(names => names !== null) ? all.flat() : [null];
    }

    /** Whether the call `n` may run `f`. */
    private runs(n: ts.CallExpression, f: ts.Node): boolean {
        const declared = this.checker.getResolvedSignature(n)?.declaration, of = declared && named(declared), own = named(f);
        return !declared || declared === f || !of || !own || of === own || this.fits(own, of);
    }

    /** Whether what is read as the member `as` may be the member `of`, of the same name: where what has `of` can be given for what has `as`. */
    private fits(of: ts.Node, as: ts.Node): boolean {
        const owner = (n: ts.Node): ts.Node => ts.isParameter(n) ? n.parent.parent : n.parent, from = owner(of), to = owner(as);
        const has = (n: ts.Node): boolean => ts.isClassLike(n) || ts.isInterfaceDeclaration(n) || ts.isTypeLiteralNode(n) || ts.isObjectLiteralExpression(n);
        if (from === to || !has(from) || !has(to) || !this.files.has(to.getSourceFile())) return from === to; // (Nothing of the project's is given for an Array)
        const typeOf = (n: ts.Node): ts.Type => (ts.isClassDeclaration(n) || ts.isInterfaceDeclaration(n)) && n.name
            ? this.checker.getDeclaredTypeOfSymbol(this.checker.getSymbolAtLocation(n.name)!) : this.checker.getTypeAtLocation(n);
        // One of the match's classes is given only for itself or for one above it
        if (ts.isClassDeclaration(from) && ts.isClassDeclaration(to) && this.simulates(from) && this.simulates(to)) return this.isBelow(from, to);
        const some = (n: ts.Node): boolean => (ts.isClassLike(n) || ts.isInterfaceDeclaration(n)) && !!n.typeParameters?.length;
        return some(from) || some(to) || this.checker.isTypeAssignableTo(typeOf(from), typeOf(to));
    }

    private isBelow(cls: ts.ClassDeclaration, above: ts.ClassDeclaration): boolean {
        for (let at: ts.Node | undefined = cls; at && ts.isClassDeclaration(at); ) {
            if (at === above) return true;
            const from: ts.Expression | undefined = at.heritageClauses?.find(c => c.token === ts.SyntaxKind.ExtendsKeyword)?.types[0]?.expression;
            at = from && this.checker.getTypeAtLocation(from).getSymbol()?.valueDeclaration;
        }
        return false;
    }

    /** The function that `e` is, or names. */
    private functionOf(e: ts.Expression | undefined): ts.SignatureDeclaration | null {
        const at = e && bare(e);
        if (!at || ts.isArrowFunction(at) || ts.isFunctionExpression(at)) return at ?? null;
        const declared = this.checker.getTypeAtLocation(at).getCallSignatures()[0]?.declaration;
        return declared && this.files.has(declared.getSourceFile()) ? declared as ts.SignatureDeclaration : null;
    }

    /** The other methods that a call of `f` may run: those by its name of what may be given for what has `f`. */
    private methodsLike(f: ts.Node): readonly ts.SignatureDeclaration[] {
        let found = this.like.get(f);
        if (!found) {
            const has = named(f), all = this.index.methods.get(has?.name.getText() ?? "") ?? [];
            this.like.set(f, found = all.filter(({ of, by }) => by !== f && this.fits(of, has!)).map(({ by }) => by));
        }
        return found;
    }

    /** ...by what is done with what the function around `e` gives, at each call of it. */
    private result(from: ts.ReturnStatement | ts.ArrowFunction, e: ts.Expression, way: Way): void {
        const f = ts.isArrowFunction(from) ? from : ts.findAncestor(from, ts.isFunctionLike), up = f?.parent;
        if (!f || !up) return;
        if (ts.isGetAccessor(f)) return this.by(this.checker.getSymbolAtLocation(f.name), way);
        const given = ts.isCallExpression(up) && ts.isPropertyAccessExpression(up.expression) && up.arguments[0] === f ? up.expression.name.text : null;
        if (given === "map" || given === "flatMap") return this.at(up as ts.CallExpression, given === "map" ? within(way, null) : way);
        if (given && !this.inMatch(e)) return;
        const name = "name" in f && f.name ? f.name as ts.Node : (ts.isVariableDeclaration(up) || ts.isPropertyDeclaration(up) || ts.isPropertyAssignment(up)) ? up.name : undefined;
        if (!name || !ts.isIdentifier(name) && !ts.isPrivateIdentifier(name)) return;
        const symbol = this.checker.getSymbolAtLocation(name)!, seen = this.seen.get(symbol) ?? new Set(), key = `() ${JSON.stringify(way)}`;
        if (seen.has(key) || way.at.length > DEEPEST) return;
        this.seen.set(symbol, seen.add(key));
        for (const n of this.usesOf(symbol)) {
            if (ts.isBindingElement(n)) continue;
            const callee = outer(ts.isPropertyAccessExpression(n.parent) && n.parent.name === n ? n.parent : n as ts.Identifier), call = callee.parent;
            if (ts.isCallExpression(call) && call.expression === callee && this.runs(call, f)) this.at(call, way);
        }
    }

    /** Whether the match runs `e`: `Sharing` finds what that puts in a second place. */
    private inMatch(e: ts.Node): boolean {
        if (this.everywhere) return false;
        for (let at = e; at; at = at.parent) {
            if (ts.isClassDeclaration(at)) return this.simulates(at);
            if (ts.isMethodDeclaration(at) && isMarked(at, "view", "local", "viewCall")
                || ts.isCallExpression(at) && at.expression !== e && ownName(this.checker, this.checker.getSymbolAtLocation(at.expression)) === "View") return false;
        }
        return false;
    }

    /** Whether `symbol` is a field that the match keeps, which has a copy of what it's given. */
    private isMatchs(symbol: ts.Symbol): boolean {
        const node = symbol.valueDeclaration, cls = node && (ts.isParameter(node) ? node.parent.parent : node.parent);
        return !this.everywhere && !!cls && ts.isClassDeclaration(cls) && !!(symbol.flags & ts.SymbolFlags.Property) && this.simulates(cls) && !isMarked(node, "local");
    }
}

/** What `symbol` is called where it's declared. */
function ownNameOf(symbol: ts.Symbol): string {
    const { valueDeclaration: node } = symbol;
    return node && (ts.isPropertyDeclaration(node) || ts.isParameter(node)) ? node.name.getText() : symbol.name;
}

/** Whether the variable that `node` is, or is one of, is exported where it's declared. */
function isExported(node: ts.Node): boolean {
    return !!(ts.getCombinedModifierFlags(node as ts.Declaration) & ts.ModifierFlags.Export);
}

/** What has the name of the function `f`: itself, or the field or the variable that it's the value of. */
function named(f: ts.Node): ts.NamedDeclaration & { readonly name: ts.Node } | null {
    const has = (f as ts.NamedDeclaration).name ? f : f.parent;
    return has && (has as ts.NamedDeclaration).name ? has as ts.NamedDeclaration & { readonly name: ts.Node } : null;
}

/** The part `key` of what has the object: a part of the object from there on, or what still has it. Null where that has none of it. */
function stepIn(way: Way, key: string | null): Way | null {
    return !way.at.length ? { at: [], into: [...way.into, key].slice(0, PART) } : isStep(way.at[0]!, key) ? { at: way.at.slice(1), into: way.into } : null;
}

/** ...what has it as its `key`. */
function within(way: Way, key: string | null): Way {
    return { at: [key, ...way.at], into: way.into };
}

/** A part of the object in a new one, by the same name. */
function part(way: Way, key: string | null): Way {
    return within(stepIn(way, key)!, key);
}

/** Where the object is in a new list of the same things: `[...STEPS]` has none of it, but what is in it. */
function copied(way: Way): Way {
    return way.at.length ? way : part(way, null);
}

/** Whether a change of the part `change` of an object is one of what is read of it. */
export function isOf(change: At, read: At): boolean {
    return read.every((key, i) => i >= change.length || isStep(change[i]!, key) && !(key === "length" && change[i] === null && change.length > i + 1)); // (Not of a list's length: LIST[0].hp = 1)
}

function isStep(one: string | null, key: string | null): boolean {
    return one === null || key === null || one === key;
}

/** What `CONFIG.ship`, `CONFIG["ship"]` reads. Null for a place that isn't written there. */
export function stepOf(e: ts.PropertyAccessExpression | ts.ElementAccessExpression): string | null {
    return ts.isPropertyAccessExpression(e) ? e.name.text : ts.isStringLiteralLike(e.argumentExpression) ? e.argumentExpression.text : null;
}

function isOne(a: ts.Symbol | undefined, b: ts.Symbol): boolean {
    return a === b || !!a?.valueDeclaration && a.valueDeclaration === b.valueDeclaration;
}

export function keyOf(name: ts.PropertyName | ts.BindingName): string | null {
    return ts.isIdentifier(name) || ts.isStringLiteralLike(name) || ts.isNumericLiteral(name) || ts.isPrivateIdentifier(name) ? name.text : null;
}

/** Whether `e` gives its left side what is on its right. */
function isPut(e: ts.BinaryExpression): boolean {
    return /^(?:\|\||&&|\?\?)?=$/.test(e.operatorToken.getText());
}

/** Whether `node` has one of these decorators. */
function isMarked(node: ts.Node, ...names: readonly string[]): boolean {
    return ts.canHaveDecorators(node) && !!ts.getDecorators(node)?.some(d => names.includes((ts.isCallExpression(d.expression) ? d.expression.expression : d.expression).getText()));
}

/** `e` with the parentheses and the types around it. */
export function outer(e: ts.Expression): ts.Expression {
    for (let up = e.parent; ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up); up = up.parent) e = up;
    return e;
}

/** `e` without what says its type and its parentheses. */
export function bare(e: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e) || ts.isTypeAssertionExpression(e)) e = e.expression;
    return e;
}

/** Whether a line gives `e` another value: `e = 1`, `e += 1`, `e++`, `delete e`, `[e, other] = [other, e]`. */
export function isGiven(e: ts.Expression): boolean {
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
