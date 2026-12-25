// What the page's Simulation.load calls say of their matches' hosting: `vite build` registers the build its Consensus
// rooms will open with (consensus.ts), so it reads the project's key where the page is given it.

import ts from "@typescript/typescript6";

/** What an option is: its text, a variable of Vite's env, or something only the running page knows. */
export type LoadOption = { readonly text: string } | { readonly env: string } | { readonly either: readonly LoadOption[] } | null;

/** A `Simulation.load(game, { hosting: ... })` call, or React Three Fiber's `<Simulation game={game} hosting=...>`. With no `hosting` it is Consensus. */
export interface Load {
    readonly file: string;
    readonly line: number;
    readonly column: number;
    /** Undefined where the call has none. */
    readonly hosting?: LoadOption;
    /** Undefined where the call has none. */
    readonly projectKey?: LoadOption;
}

/** Whether the page's code opens or joins rooms: `Session.open()` or `Session.join(code)`, said anywhere in it. */
export function opensRooms(program: ts.Program): boolean {
    const visit = (node: ts.Node): boolean => (ts.isPropertyAccessExpression(node) && (node.name.text === "open" || node.name.text === "join")
        && ts.isIdentifier(node.expression) && node.expression.text === "Session") || (ts.forEachChild(node, visit) ?? false);
    return program.getSourceFiles().some(file => !file.isDeclarationFile && !/[\\/]node_modules[\\/]/.test(file.fileName)
        && /\bSession\b/.test(file.text) && visit(file));
}

export function loadsOf(program: ts.Program): Load[] {
    const checker = program.getTypeChecker();
    const loads: Load[] = [];
    for (const file of program.getSourceFiles()) {
        if (file.isDeclarationFile || /[\\/]node_modules[\\/]/.test(file.fileName) || !/\.load\b|<Simulation\b/.test(file.text)) continue;
        const add = (node: ts.Node, hosting: LoadOption | undefined, projectKey: LoadOption | undefined): void => {
            const { line, character } = file.getLineAndCharacterOfPosition(node.getStart(file));
            loads.push({ file: file.fileName, line: line + 1, column: character + 1, ...(hosting !== undefined ? { hosting } : {}),
                ...(projectKey !== undefined ? { projectKey } : {}) });
        };
        const visit = (node: ts.Node): void => {
            if (ts.isCallExpression(node) && ts.isPropertyAccessExpression(node.expression) && node.expression.name.text === "load"
                && node.arguments[0] && isSimulation(checker, node.expression.expression)) {
                const options = node.arguments[1];
                add(node, options && option(checker, options, "hosting"), options && option(checker, options, "projectKey"));
            } else if ((ts.isJsxSelfClosingElement(node) || ts.isJsxOpeningElement(node)) && ts.isIdentifier(node.tagName)
                && isComponent(checker, node.tagName)) {
                add(node, attribute(checker, node.attributes, "hosting"), attribute(checker, node.attributes, "projectKey"));
            }
            ts.forEachChild(node, visit);
        };
        visit(file);
    }
    return loads;
}

/** The text an option comes to with this env: null for one only the running page knows. */
export function optionText(value: LoadOption, env: Readonly<Record<string, unknown>>): string | null {
    if (!value) return null;
    if ("text" in value) return value.text;
    if ("env" in value) return env[value.env] === undefined ? "" : String(env[value.env]);
    for (const one of value.either) {
        const text = optionText(one, env);
        if (text !== "") return text; // The first that says something, or that can't be known
    }
    return "";
}

/** @purrnet/r3f's <Simulation>, whatever the page's import calls it: the package has other components. */
function isComponent(checker: ts.TypeChecker, name: ts.Identifier): boolean {
    const symbol = checker.getSymbolAtLocation(name);
    return !!symbol && !!(symbol.flags & ts.SymbolFlags.Alias) && checker.getAliasedSymbol(symbol).name === "Simulation" && isSimulation(checker, name);
}

/** The Simulation of @purrnet/cheetah or @purrnet/three, or a class that extends one. */
function isSimulation(checker: ts.TypeChecker, node: ts.Expression): boolean {
    let symbol = checker.getSymbolAtLocation(node);
    for (let depth = 0; symbol && depth < 8; depth++) {
        if (symbol.flags & ts.SymbolFlags.Alias) {
            const from = symbol.declarations?.map(d => ts.findAncestor(d, ts.isImportDeclaration)).find(d => d);
            if (from && ts.isStringLiteral(from.moduleSpecifier) && from.moduleSpecifier.text.startsWith("@purrnet/")) return true;
            symbol = checker.getAliasedSymbol(symbol);
        }
        const declared = symbol.declarations?.find(ts.isClassDeclaration);
        const parent = declared?.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0]?.expression;
        symbol = parent ? checker.getSymbolAtLocation(parent) : undefined;
    }
    return false;
}

/** An element's option: undefined where it has none. */
function attribute(checker: ts.TypeChecker, attributes: ts.JsxAttributes, name: string): LoadOption | undefined {
    for (let i = attributes.properties.length - 1; i >= 0; i--) {
        const property = attributes.properties[i]!;
        if (ts.isJsxSpreadAttribute(property)) {
            const spread = option(checker, property.expression, name);
            if (spread !== undefined) return spread;
        } else if (property.name.getText() === name) {
            const value = property.initializer;
            if (value && ts.isStringLiteral(value)) return { text: value.text };
            return value && ts.isJsxExpression(value) && value.expression ? valueOf(checker, value.expression) : null;
        }
    }
    return undefined;
}

/** An options object's option: undefined where it has none. */
function option(checker: ts.TypeChecker, options: ts.Expression, name: string): LoadOption | undefined {
    const object = known(checker, options);
    if (ts.isObjectLiteralExpression(object)) {
        for (let i = object.properties.length - 1; i >= 0; i--) {
            const property = object.properties[i]!;
            if (ts.isSpreadAssignment(property)) {
                const spread = option(checker, property.expression, name);
                if (spread !== undefined) return spread;
            } else if (property.name && !ts.isComputedPropertyName(property.name) && property.name.getText().replace(/^["']|["']$/g, "") === name) {
                if (ts.isPropertyAssignment(property)) return valueOf(checker, property.initializer);
                return ts.isShorthandPropertyAssignment(property) ? valueOf(checker, property.name, checker.getShorthandAssignmentValueSymbol(property)) : null;
            }
        }
        return undefined;
    }
    // Made elsewhere: its type says whether it has the option, and at times what it is
    const property = checker.getTypeAtLocation(object).getProperty(name);
    if (!property) return undefined;
    const type = checker.getTypeOfSymbolAtLocation(property, object);
    return type.isStringLiteral() ? { text: type.value } : null;
}

/** An expression without what TypeScript alone reads, or what a const is given. */
function known(checker: ts.TypeChecker, node: ts.Expression, symbol?: ts.Symbol): ts.Expression {
    for (let depth = 0; depth < 8; depth++) {
        while (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
        if (!ts.isIdentifier(node)) break;
        let of = symbol ?? checker.getSymbolAtLocation(node);
        symbol = undefined;
        if (of && of.flags & ts.SymbolFlags.Alias) of = checker.getAliasedSymbol(of);
        const declared = of?.valueDeclaration;
        if (!declared || !ts.isVariableDeclaration(declared) || !declared.initializer
            || !(ts.getCombinedNodeFlags(declared) & ts.NodeFlags.Const)) break;
        node = declared.initializer;
    }
    return node;
}

function valueOf(checker: ts.TypeChecker, expression: ts.Expression, symbol?: ts.Symbol): LoadOption {
    const node = known(checker, expression, symbol);
    if (ts.isStringLiteralLike(node)) return { text: node.text };
    if (ts.isPropertyAccessExpression(node) || ts.isElementAccessExpression(node)) {
        const name = ts.isPropertyAccessExpression(node) ? node.name.text
            : ts.isStringLiteralLike(node.argumentExpression) ? node.argumentExpression.text : null;
        if (name && node.expression.getText().replace(/\s/g, "") === "import.meta.env") return { env: name };
    }
    if (ts.isBinaryExpression(node) && (node.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken
        || node.operatorToken.kind === ts.SyntaxKind.BarBarToken)) {
        return { either: [valueOf(checker, node.left), valueOf(checker, node.right)] };
    }
    const type = checker.getTypeAtLocation(node);
    if (type.isStringLiteral()) return { text: type.value };
    return type.flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Null) ? { text: "" } : null;
}
