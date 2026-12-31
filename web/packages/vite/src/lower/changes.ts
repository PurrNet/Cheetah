// Whether a line of the project changes an object that has a name outside the classes: `const STEPS = [4, 6]`. TypeScript has one object by
// however many names and in however many places, so it's followed into each: a variable, a parameter, a page class's field, a list or an object
// that it's put in, what a function gives. `At` is the way to it from there: "steps" for { steps: STEPS }, and nothing for itself.

import ts from "@typescript/typescript6";
import { ownName } from "./classes.js";

/** From what a name has to the object, or to a part of it: each step a field's name, or null for any place in a list. */
type At = readonly (string | null)[];

/** The methods that change the list, Map or Set they're called on. */
const CHANGES = new Set(["push", "pop", "shift", "unshift", "splice", "sort", "reverse", "fill", "copyWithin", "set", "add", "delete", "clear"]);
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

export class Changes {
    private readonly called = new Map<ts.SourceFile, Map<ts.Symbol, Set<string>>>();
    private readonly written = new Map<boolean, { readonly fields: ReadonlyMap<ts.Node, ts.Node>; readonly types: ReadonlyMap<ts.Type, ts.Node> }>();
    private readonly seen = new Map<ts.Symbol, Set<string>>();
    /** Whether the match's own code is followed all the way too. */
    private everywhere = false;

    /** `simulates`: whether a class is the match's, in which `Sharing` finds what an object is put in. */
    constructor(private readonly checker: ts.TypeChecker, private readonly sources: readonly ts.SourceFile[], private readonly simulates: (cls: ts.ClassDeclaration) => boolean) {}

    /**
     * The first line that gives `symbol` another value, or changes the object it has. Null where none does. What the match's code puts in
     * a field or in a list is `Sharing`'s to find, unless it's looked for `everywhere`.
     */
    of(symbol: ts.Symbol, everywhere = false): ts.Node | null {
        this.seen.clear();
        this.everywhere = everywhere;
        return this.by(symbol, [], true);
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
    private by(symbol: ts.Symbol | undefined, at: At, itself = false): ts.Node | null {
        const key = JSON.stringify(at), seen = symbol && (this.seen.get(symbol) ?? new Set());
        if (!symbol || !seen || seen.has(key) || at.length > DEEPEST || this.isMatchs(symbol)) return null;
        this.seen.set(symbol, seen.add(key));
        for (const file of this.sources) {
            const names = this.namesIn(file, symbol);
            if (![...names].some(name => file.text.includes(name))) continue;
            let found: ts.Node | null = null;
            const visit = (n: ts.Node): void => {
                if (found || ts.isTypeNode(n) || ts.isImportDeclaration(n) || ts.isExportDeclaration(n)) return;
                if (ts.isBindingElement(n) && ts.isObjectBindingPattern(n.parent) && names.has((n.propertyName ?? n.name).getText()) && this.isTaken(n, symbol)) {
                    found = this.named(n.name, at); // const { list } = this;
                }
                if ((ts.isIdentifier(n) || ts.isPrivateIdentifier(n)) && names.has(n.text) && n.parent !== symbol.valueDeclaration && this.is(n, symbol)) {
                    const use = ts.isPropertyAccessExpression(n.parent) && n.parent.name === n ? n.parent : n as ts.Identifier;
                    if (itself || !isGiven(use)) found = this.at(use, at); // (One that is given another object from there on changes none)
                    return;
                }
                ts.forEachChild(n, visit);
            };
            visit(file);
            if (found) return found;
        }
        return null;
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
        const { valueDeclaration: node } = symbol, own = node && ts.isPropertyDeclaration(node) || node && ts.isParameter(node) ? node.name.getText() : symbol.name;
        return new Set([own, ...called.get(symbol) ?? []]);
    }

    /** ...by what the names in `name` are given: a variable's, a parameter's, those of `{ size, speed }`. */
    private named(name: ts.BindingName, at: At): ts.Node | null {
        if (ts.isIdentifier(name)) return this.holds(this.checker.getTypeAtLocation(name)) ? this.by(this.checker.getSymbolAtLocation(name), at) : null;
        for (const e of name.elements) {
            if (!ts.isBindingElement(e)) continue;
            const key = ts.isArrayBindingPattern(name) || e.dotDotDotToken ? null : keyOf(e.propertyName ?? e.name);
            if (at.length && !isStep(at[0]!, key)) continue;
            const found = this.named(e.name, e.dotDotDotToken ? inNew(at) : at.slice(1));
            if (found) return found;
        }
        return null;
    }

    // ---------------------------------------------------------------------------------------------------- by an expression

    /** ...by what is done with `e`, in which the object is `at`. */
    private at(e: ts.Expression, at: At): ts.Node | null {
        for (;;) {
            const up = e.parent;
            if (ts.isParenthesizedExpression(up) || ts.isNonNullExpression(up) || ts.isAsExpression(up) || ts.isSatisfiesExpression(up) || ts.isTypeAssertionExpression(up) || ts.isAwaitExpression(up)) {
                e = up;
                continue;
            }
            if (isGiven(e)) return at.length ? null : e;
            if (!this.holds(this.checker.getTypeAtLocation(e))) return null;
            if ((ts.isPropertyAccessExpression(up) || ts.isElementAccessExpression(up)) && up.expression === e) {
                const call = ts.isCallExpression(up.parent) && up.parent.expression === up ? up.parent : null;
                if (call) {
                    const next = this.method(call, ts.isPropertyAccessExpression(up) ? up.name.text : "", at);
                    if (!Array.isArray(next)) return next as ts.Node | null;
                    [e, at] = [call, next];
                    continue;
                }
                if (at.length) {
                    if (!isStep(at[0]!, ts.isPropertyAccessExpression(up) ? up.name.text : ts.isStringLiteralLike(up.argumentExpression) ? up.argumentExpression.text : null)) return null;
                    if (at.length === 1 && isGiven(outer(up))) return null; // (Another object in its place)
                }
                [e, at] = [up, at.slice(1)];
            } else if (ts.isBinaryExpression(up) && /^(?:\|\||&&|\?\?|,)$/.test(up.operatorToken.getText()) || ts.isConditionalExpression(up) && up.condition !== e) e = up;
            else if ((ts.isVariableDeclaration(up) || ts.isParameter(up) || ts.isBindingElement(up)) && up.initializer === e) return this.named(up.name, at);
            else if (ts.isForOfStatement(up) && up.expression === e) return ts.isVariableDeclarationList(up.initializer) ? this.named(up.initializer.declarations[0]!.name, at.slice(1)) : this.put(up.initializer, at.slice(1));
            else if ((ts.isCallExpression(up) || ts.isNewExpression(up)) && up.arguments?.includes(e)) {
                const next = this.given(up, up.arguments.indexOf(e), e, at);
                if (!Array.isArray(next)) return next as ts.Node | null;
                [e, at] = [up, next];
            } else if (ts.isReturnStatement(up) || ts.isArrowFunction(up)) return this.result(up, e, at);
            else if (this.inMatch(e)) return ts.isBinaryExpression(up) && up.right === e && isPut(up) && ts.isIdentifier(bare(up.left)) ? this.put(up.left, at) : null; // (Sharing finds these)
            else if (ts.isPropertyDeclaration(up) && up.initializer === e) return this.by(this.checker.getSymbolAtLocation(up.name), at);
            else if (ts.isBinaryExpression(up) && up.right === e && isPut(up)) {
                const found = this.put(up.left, at);
                if (found) return found;
                e = up;
            } else if (ts.isArrayLiteralExpression(up)) [e, at] = [up, [null, ...at]];
            else if (ts.isPropertyAssignment(up) || ts.isShorthandPropertyAssignment(up)) [e, at] = [up.parent, [keyOf(up.name), ...at]];
            else if (ts.isSpreadAssignment(up)) return this.spread(up, inNew(at));
            else if (ts.isSpreadElement(up)) {
                if (ts.isArrayLiteralExpression(up.parent)) [e, at] = [up.parent, inNew(at)];
                else if (ts.isCallExpression(up.parent) || ts.isNewExpression(up.parent)) { // add(...STEPS)
                    const next = this.given(up.parent, up.parent.arguments!.indexOf(up), up, at.slice(1));
                    if (!Array.isArray(next)) return next as ts.Node | null;
                    [e, at] = [up.parent, next];
                } else return this.lost(e);
            } else return ts.isJsxExpression(up) || ts.isYieldExpression(up) ? this.lost(e) : null;
        }
    }

    /** ...by what is done with `{ ...RULES, gaps: [] }`, which has all that RULES has but what is written after it. */
    private spread(e: ts.SpreadAssignment, at: At): ts.Node | null {
        const all = e.parent.properties, after = new Set(all.slice(all.indexOf(e) + 1).map(p => p.name && keyOf(p.name)));
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(e.expression)), names = type.getProperties().map(p => p.name);
        if (!names.length || type.isUnion()) return this.at(e.parent, at);
        for (const name of names) {
            const found = isStep(at[0]!, name) && !after.has(name) && this.at(e.parent, [name, ...at.slice(1)]);
            if (found) return found;
        }
        return null;
    }

    /** ...by a method called on it, or where the object is in what the method gives. */
    private method(call: ts.CallExpression, name: string, at: At): ts.Node | null | At {
        if (!at.length && CHANGES.has(name)) return call;
        const each = EACH[name], by = each === undefined ? null : this.functionOf(call.arguments[0]);
        for (const [param, to] of by ? [[by.parameters[each!], at.slice(1)], [by.parameters[each! + 2], at]] as const : []) {
            const found = param && this.named(param.name, to);
            if (found) return found;
        }
        if (name === "sort" && by === null && call.arguments[0]) return at;
        return NEW.has(name) ? inNew(at) : name === "entries" ? [null, ...inNew(at)] : SAME.has(name) ? at : at.slice(1);
    }

    /** ...by a place that is given it: `this.steps = STEPS`, `all[2] = STEPS`. */
    private put(to: ts.Expression, at: At): ts.Node | null {
        to = bare(to);
        if (ts.isIdentifier(to)) return this.by(this.checker.getSymbolAtLocation(to), at);
        if (ts.isPropertyAccessExpression(to)) return this.by(this.checker.getSymbolAtLocation(to.name), at);
        if (ts.isElementAccessExpression(to)) {
            const key = ts.isStringLiteralLike(to.argumentExpression) ? to.argumentExpression.text : null, field = key === null ? undefined : this.checker.getTypeAtLocation(to.expression).getProperty(key);
            return field ? this.by(field, at) : this.put(to.expression, [key, ...at]);
        }
        const from = ts.isCallExpression(to) && ts.isPropertyAccessExpression(to.expression) ? to.expression : null;
        return from && !CHANGES.has(from.name.text) ? this.put(from.expression, [null, ...at]) : null; // this.byName.get("a")!.push(STEPS)
    }

    /** ...by what a call does with what it's given at `n`, or where the object is in what it gives. */
    private given(call: ts.CallExpression | ts.NewExpression, n: number, given: ts.Expression, at: At): ts.Node | null | At {
        const declared = this.checker.getResolvedSignature(call)?.declaration;
        if (declared && this.sources.includes(declared.getSourceFile())) {
            const all = ts.isMethodDeclaration(declared) || ts.isMethodSignature(declared) || ts.isPropertySignature(declared.parent) ? [declared, ...this.methodsLike(declared)] : [declared];
            if (all.every(f => !(f as ts.FunctionLikeDeclaration).body)) return this.lost(given);
            for (const { parameters } of all) {
                const param = parameters[n] ?? (parameters.at(-1) as ts.ParameterDeclaration | undefined);
                if (!param || !ts.isParameter(param) || !parameters[n] && !param.dotDotDotToken) continue;
                const to = param.dotDotDotToken ? [null, ...at] : at;
                const found = this.named(param.name, to) ?? (ts.isParameterPropertyDeclaration(param, param.parent) && ts.isIdentifier(param.name)
                    ? this.by(this.checker.getSymbolsOfParameterPropertyDeclaration(param, param.name.text).find(s => s.flags & ts.SymbolFlags.Property), to) : null);
                if (found) return found;
            }
            return null;
        }
        const name = call.expression.getText().replace(/\s+/g, ""), last = name.slice(name.lastIndexOf(".") + 1), on = ts.isPropertyAccessExpression(call.expression) ? call.expression.expression : null;
        if (CHANGE.test(name)) {
            if (n === 0) return at.length ? at : call;
            return name === "Object.assign" && !this.inMatch(call) ? this.put(call.arguments![0]!, inNew(at)) ?? inNew(at) : null;
        }
        if (/\.(?:call|apply|bind)$/.test(name)) return this.lost(given);
        if (/^(?:Object\.(?:values|entries|freeze|seal)|Array\.(?:from|of))$/.test(name)) {
            return last === "freeze" || last === "seal" ? at : last === "of" ? [null, ...at] : last === "from" ? inNew(at) : last === "values" ? [null, ...at.slice(1)] : [null, null, ...at.slice(1)];
        }
        if (ts.isNewExpression(call) && /^(?:Weak)?(?:Map|Set)$/.test(name)) return name.endsWith("Set") ? inNew(at) : [null, ...at.slice(2)];
        if (on && PUTS.has(last) && this.holds(this.checker.getTypeAtLocation(on))) return this.inMatch(call) ? null : this.put(on, [null, ...at]);
        if (on && last === "concat") return inNew(at);
        if (on && (last === "reduce" || last === "reduceRight") && n === 1) {
            const first = this.functionOf(call.arguments![0])?.parameters[0];
            return first && this.named(first.name, at) || at;
        }
        // gui.add(CONFIG, "speed"): a panel that sets a part of it by its name
        const has = this.checker.getNonNullableType(this.checker.getTypeAtLocation(given));
        return !at.length && !name.startsWith("Object.") && (call.arguments ?? []).some(a => a !== given && ts.isStringLiteralLike(a) && !!has.getProperty(a.text)) ? call : null;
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
        if (from === to || !has(from) || !has(to) || !this.sources.includes(to.getSourceFile())) return from === to; // (Nothing of the project's is given for an Array)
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
        return declared && this.sources.includes(declared.getSourceFile()) ? declared as ts.SignatureDeclaration : null;
    }

    /** The other methods that a call of `f` may run: those by its name of what may be given for what has `f`. */
    private methodsLike(f: ts.Node): ts.SignatureDeclaration[] {
        const has = named(f), text = has?.name.getText(), found: ts.SignatureDeclaration[] = [];
        const visit = (n: ts.Node): void => {
            const by = ts.isMethodDeclaration(n) ? n : (ts.isPropertyDeclaration(n) || ts.isPropertyAssignment(n)) && n.initializer && ts.isArrowFunction(n.initializer) ? n.initializer : null;
            if (by && by !== f && (n as ts.MethodDeclaration).name.getText() === text && this.fits(n, has!)) found.push(by);
            ts.forEachChild(n, visit);
        };
        if (text) for (const file of this.sources) if (file.text.includes(text)) visit(file);
        return found;
    }

    /** ...by what is done with what the function around `e` gives, at each call of it. */
    private result(from: ts.ReturnStatement | ts.ArrowFunction, e: ts.Expression, at: At): ts.Node | null {
        const f = ts.isArrowFunction(from) ? from : ts.findAncestor(from, ts.isFunctionLike), up = f?.parent;
        if (!f || !up) return null;
        if (ts.isGetAccessor(f)) return this.by(this.checker.getSymbolAtLocation(f.name), at);
        const given = ts.isCallExpression(up) && ts.isPropertyAccessExpression(up.expression) && up.arguments[0] === f ? up.expression.name.text : null;
        if (given && !this.inMatch(e)) return given === "map" || given === "flatMap" ? this.at(up as ts.CallExpression, given === "map" ? [null, ...at] : at) : given in EACH ? null : this.lost(e);
        const name = "name" in f && f.name ? f.name as ts.Node : (ts.isVariableDeclaration(up) || ts.isPropertyDeclaration(up) || ts.isPropertyAssignment(up)) ? up.name : undefined;
        if (!name || !ts.isIdentifier(name) && !ts.isPrivateIdentifier(name)) return this.lost(e);
        const seen = this.seen.get(this.checker.getSymbolAtLocation(name)!) ?? new Set(), key = `() ${JSON.stringify(at)}`;
        if (seen.has(key) || at.length > DEEPEST) return null;
        this.seen.set(this.checker.getSymbolAtLocation(name)!, seen.add(key));
        for (const file of this.sources) {
            if (!file.text.includes(name.text)) continue;
            let found: ts.Node | null = null;
            const visit = (n: ts.Node): void => {
                if (found || ts.isTypeNode(n)) return;
                if (ts.isCallExpression(n)) {
                    const callee = bare(n.expression), called = ts.isPropertyAccessExpression(callee) ? callee.name.text : ts.isIdentifier(callee) ? callee.text : null;
                    if ((called === name.text || called !== null && this.namesIn(file, this.checker.getSymbolAtLocation(name)!).has(called)) && this.runs(n, f)) found = this.at(n, at);
                }
                if (!found) ts.forEachChild(n, visit);
            };
            visit(file);
            if (found) return found;
        }
        return null;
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

    // ---------------------------------------------------------------------------------------------------- by its type alone

    /** The page's line that changes something of `e`'s type, by whatever has it: `e` went where nothing follows it. */
    private lost(e: ts.Expression): ts.Node | null {
        if (this.inMatch(e)) return null;
        let written = this.written.get(this.everywhere);
        if (!written) {
            const fields = new Map<ts.Node, ts.Node>(), types = new Map<ts.Type, ts.Node>();
            const field = (symbol: ts.Symbol | undefined, n: ts.Node): void => { for (const d of symbol?.declarations ?? []) if (!fields.has(d)) fields.set(d, n); };
            const visit = (n: ts.Node): void => {
                if (ts.isTypeNode(n)) return;
                if (ts.isPropertyAccessExpression(n) && isGiven(n) && !this.inMatch(n)) field(this.checker.getSymbolAtLocation(n.name), n);
                const changed = ts.isElementAccessExpression(n) && isGiven(n) ? n.expression
                    : ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && CHANGES.has(n.expression.name.text) ? n.expression.expression : null;
                if (changed && !this.inMatch(n)) {
                    const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(changed));
                    if (ts.isElementAccessExpression(n) && ts.isStringLiteralLike(n.argumentExpression)) field(type.getProperty(n.argumentExpression.text), n);
                    else types.set(type, n);
                }
                ts.forEachChild(n, visit);
            };
            for (const file of this.sources) visit(file);
            this.written.set(this.everywhere, written = { fields, types });
        }
        const { fields, types } = written, seen = new Set<ts.Type>(), look = (type: ts.Type): ts.Node | null => {
            type = this.checker.getNonNullableType(type);
            if (seen.has(type) || !this.holds(type)) return null;
            seen.add(type);
            const parts = this.checker.isArrayType(type) || this.checker.isTupleType(type) ? this.checker.getTypeArguments(type as ts.TypeReference).map(look)
                : type.getProperties().filter(p => p.valueDeclaration && this.sources.includes(p.valueDeclaration.getSourceFile()))
                    .map(p => p.declarations!.map(d => fields.get(d)).find(Boolean) ?? look(this.checker.getTypeOfSymbol(p)));
            return types.get(type) ?? parts.find(Boolean) ?? null;
        };
        return look(this.checker.getTypeAtLocation(e));
    }
}

/** What has the name of the function `f`: itself, or the field or the variable that it's the value of. */
function named(f: ts.Node): ts.NamedDeclaration & { readonly name: ts.Node } | null {
    const has = (f as ts.NamedDeclaration).name ? f : f.parent;
    return has && (has as ts.NamedDeclaration).name ? has as ts.NamedDeclaration & { readonly name: ts.Node } : null;
}

/** Where the object is in a new list or object of the same things: `[...STEPS]` has none of it, but what is in it. */
function inNew(at: At): At {
    return at.length ? at : [null];
}

function isStep(one: string | null, key: string | null): boolean {
    return one === null || key === null || one === key;
}

function isOne(a: ts.Symbol | undefined, b: ts.Symbol): boolean {
    return a === b || !!a?.valueDeclaration && a.valueDeclaration === b.valueDeclaration;
}

function keyOf(name: ts.PropertyName | ts.BindingName): string | null {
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
function outer(e: ts.Expression): ts.Expression {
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
