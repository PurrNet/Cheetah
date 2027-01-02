// What calls each function of a project, what is handed it by name, and what is put in each variable and field: gathered once,
// as the types of every call of a project take long to ask.

import ts from "@typescript/typescript6";

export interface Calls {
    /** The calls of `method`: of it, of what it overrides, and of the interface's it's there for. */
    of(method: ts.SignatureDeclaration): readonly ts.CallExpression[];
    /** Where `method` is named and not called: `requestAnimationFrame(this.loop)`. An arrow function written where it's handed over is there itself. */
    handed(method: ts.SignatureDeclaration): readonly ts.Expression[];
    /** What lines put in a variable or a field after it's made. Null for one that isn't known: `this.time++`, `[dt] = ...`. */
    puts(symbol: ts.Symbol): readonly (Put | null)[];
    /** Where the project makes an object of `node` with `new`. */
    made(node: ts.ClassLikeDeclaration): readonly ts.NewExpression[];
    /** Each place of the project that has the name `word`, whatever it means there. */
    named(word: string): readonly ts.Identifier[];
    /** ...and each that means `symbol`. */
    places(symbol: ts.Symbol): readonly ts.Identifier[];
}

/** `to = by`, or `to += by`. */
export interface Put {
    readonly op: ts.SyntaxKind;
    readonly by: ts.Expression;
}

/** What `on.name` is declared as. */
export function memberDeclaration(checker: ts.TypeChecker, on: ts.PropertyAccessExpression): ts.Declaration | undefined {
    let symbol = checker.getSymbolAtLocation(on.name);
    if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
    return symbol?.valueDeclaration ?? symbol?.declarations?.[0];
}

/** The name `f` is called by: its own, or that of the field or the variable it's put in. */
function nameOf(f: ts.SignatureDeclaration): ts.Node | undefined {
    if (f.name || !ts.isArrowFunction(f) && !ts.isFunctionExpression(f)) return f.name;
    return ts.isPropertyDeclaration(f.parent) || ts.isVariableDeclaration(f.parent) ? f.parent.name : undefined;
}

export function callsOf(checker: ts.TypeChecker, sources: readonly ts.SourceFile[]): Calls {
    // (By the words alone: what each of them means is asked of those with the name that is looked for)
    const named = new Map<string, ts.Identifier[]>(), news: ts.NewExpression[] = [];
    const look = (n: ts.Node): void => {
        if (ts.isIdentifier(n) && n.text) (named.get(n.text) ?? named.set(n.text, []).get(n.text)!).push(n);
        if (ts.isNewExpression(n)) news.push(n);
        ts.forEachChild(n, look);
    };
    for (const file of sources) look(file);
    /** The places of each name by what they mean there, in their order: each is asked once, however many classes have a method of that name. */
    const meant = new Map<string, Map<ts.Symbol, { readonly at: ts.Identifier; readonly i: number }[]>>();
    const places = (word: string, symbols: ReadonlySet<ts.Symbol>): readonly ts.Identifier[] => {
        let by = meant.get(word);
        if (!by) {
            meant.set(word, by = new Map());
            for (const [i, at] of (named.get(word) ?? []).entries()) {
                let symbol = checker.getSymbolAtLocation(at);
                if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
                // (`for (const one of [ship, rock]) one.update(dt)`: of each)
                for (const one of symbol ? new Set([symbol, ...symbol.flags & ts.SymbolFlags.Transient ? checker.getRootSymbols(symbol) : []]) : []) (by.get(one) ?? by.set(one, []).get(one)!).push({ at, i });
            }
        }
        const all = [...symbols].flatMap(s => by.get(s) ?? []);
        return symbols.size < 2 ? all.map(p => p.at) : [...new Set(all.sort((a, b) => a.i - b.i).map(p => p.at))];
    };

    /** `f`'s own symbol, those it overrides, and those of the interfaces that its class and the ones above it implement. */
    const symbols = (f: ts.SignatureDeclaration): Set<ts.Symbol> => {
        const name = nameOf(f), own = name && checker.getSymbolAtLocation(name), all = new Set<ts.Symbol>(own ? [own] : []);
        const member = name?.parent, seen = new Set<ts.Node>();
        const above = (node: ts.ClassLikeDeclaration | ts.InterfaceDeclaration): void => {
            if (seen.has(node)) return;
            seen.add(node);
            for (const type of (node.heritageClauses ?? []).flatMap(c => [...c.types])) {
                const symbol = checker.getTypeAtLocation(type).getSymbol(), has = symbol?.members?.get(own!.escapedName);
                if (has) all.add(has);
                for (const d of symbol?.declarations ?? []) if (ts.isClassLike(d) || ts.isInterfaceDeclaration(d)) above(d);
            }
        };
        if (own && member && (ts.isMethodDeclaration(member) || ts.isPropertyDeclaration(member)) && ts.isClassLike(member.parent)) above(member.parent);
        return all;
    };
    const uses = new Map<ts.SignatureDeclaration, { calls: ts.CallExpression[]; handed: ts.Expression[] }>();
    const usesOf = (f: ts.SignatureDeclaration) => {
        const kept = uses.get(f);
        if (kept) return kept;
        const found = { calls: [] as ts.CallExpression[], handed: [] as ts.Expression[] }, name = nameOf(f);
        uses.set(f, found);
        if (!name) {
            if (ts.isArrowFunction(f) || ts.isFunctionExpression(f)) found.handed.push(f);
            return found;
        }
        for (const at of places((name as ts.Identifier).text, symbols(f))) {
            if (at === name) continue;
            let e: ts.Node = ts.isPropertyAccessExpression(at.parent) && at.parent.name === at ? at.parent : at;
            if (!ts.isExpression(e) || (e.parent as Partial<ts.NamedDeclaration>).name === e || ts.isImportSpecifier(e.parent) || ts.isExportSpecifier(e.parent)) continue;
            while (ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent)) e = e.parent;
            if (ts.isCallExpression(e.parent) && e.parent.expression === e) found.calls.push(e.parent);
            else found.handed.push(e as ts.Expression);
        }
        return found;
    };
    const puts = new Map<ts.Symbol, (Put | null)[]>();
    let makes: Map<ts.Symbol, ts.NewExpression[]> | undefined;
    const makesOf = () => {
        if (makes) return makes;
        makes = new Map();
        for (const n of news) {
            let of = checker.getSymbolAtLocation(n.expression);
            if (of && of.flags & ts.SymbolFlags.Alias) of = checker.getAliasedSymbol(of);
            if (of) (makes.get(of) ?? makes.set(of, []).get(of)!).push(n);
        }
        return makes;
    };
    return {
        of: f => usesOf(f).calls,
        handed: f => usesOf(f).handed,
        puts(symbol) {
            const kept = puts.get(symbol);
            if (kept) return kept;
            const all: (Put | null)[] = [];
            puts.set(symbol, all);
            for (const at of places(symbol.name, new Set([symbol]))) {
                let e: ts.Node = ts.isPropertyAccessExpression(at.parent) && at.parent.name === at ? at.parent : at;
                while (ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent)) e = e.parent;
                const by = e.parent, isPut = ts.isBinaryExpression(by) && by.left === e && by.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && by.operatorToken.kind <= ts.SyntaxKind.LastAssignment;
                const isStep = (ts.isPrefixUnaryExpression(by) || ts.isPostfixUnaryExpression(by)) && (by.operator === ts.SyntaxKind.PlusPlusToken || by.operator === ts.SyntaxKind.MinusMinusToken);
                const isApart = ts.isArrayLiteralExpression(by) || ts.isShorthandPropertyAssignment(by) || ts.isPropertyAssignment(by) && by.initializer === e; // ([dt] = ..., which a list of it isn't)
                if (!isPut && !isStep && !(isApart && isTarget(by))) continue;
                all.push(isPut ? { op: (by as ts.BinaryExpression).operatorToken.kind, by: (by as ts.BinaryExpression).right } : null);
            }
            return all;
        },
        made(node) {
            const symbol = node.name && checker.getSymbolAtLocation(node.name);
            return symbol && makesOf().get(symbol) || [];
        },
        named: word => named.get(word) ?? [],
        places: symbol => places(symbol.name, new Set([symbol])),
    };
}

/** Whether `node` is what a line takes apart into: `[a, b] = ...`. */
function isTarget(node: ts.Node): boolean {
    while (ts.isArrayLiteralExpression(node.parent) || ts.isObjectLiteralExpression(node.parent) || ts.isPropertyAssignment(node.parent) || ts.isShorthandPropertyAssignment(node.parent)) node = node.parent;
    return ts.isBinaryExpression(node.parent) && node.parent.left === node && node.parent.operatorToken.kind === ts.SyntaxKind.EqualsToken;
}
