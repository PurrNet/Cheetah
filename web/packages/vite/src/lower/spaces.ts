/**
 * `import * as units from "./units.js"`: a class or an entity of that file, `units.Enemy`, is read by a name of its own where
 * simulated code asks it for something or hands it on, `units.Enemy.findAll()` and `x instanceof units.Enemy`, as if it was
 * imported by itself. The rewriter writes the name there (rewritten.ts) and the import at the file's end.
 */
import ts from "@typescript/typescript6";

/** What a file names through a namespace: what each is read as, where it stands, and the imports for that. */
export interface Spaced {
    readonly at: ReadonlyMap<ts.Node, string>;
    /** What is said of each, by its name here: `units.Enemy`. */
    readonly names: ReadonlyMap<string, string>;
    readonly imports: string;
}

const NONE: Spaced = { at: new Map(), names: new Map(), imports: "" };

/** Whether `units.Enemy` is asked for something, or is the class that something else asks about. */
function isAsked(n: ts.Node, parent = n.parent): boolean {
    return ts.isPropertyAccessExpression(parent) && parent.expression === n || ts.isCallExpression(parent) && parent.expression !== n
        || ts.isBinaryExpression(parent) && parent.operatorToken.kind === ts.SyntaxKind.InstanceOfKeyword && parent.right === n;
}

/** ...in `file`, of the files of `sources`. `isMatchs`: whether the match runs a node. */
export function spacesIn(checker: ts.TypeChecker, file: ts.SourceFile, sources: ReadonlySet<ts.SourceFile>, isMatchs: (node: ts.Node) => boolean): Spaced {
    const spaces = new Map<ts.Symbol, string>();
    for (const s of file.statements) {
        const named = ts.isImportDeclaration(s) ? s.importClause?.namedBindings : undefined, of = named && ts.isNamespaceImport(named) ? checker.getSymbolAtLocation((s as ts.ImportDeclaration).moduleSpecifier)?.valueDeclaration : undefined;
        if (of && ts.isSourceFile(of) && sources.has(of)) spaces.set(checker.getSymbolAtLocation((named as ts.NamespaceImport).name)!, (s as ts.ImportDeclaration).moduleSpecifier.getText(file));
    }
    if (!spaces.size) return NONE;
    const at = new Map<ts.Node, string>(), names = new Map<string, string>(), all = new Map<string, string>(), words = new Set([...spaces.keys()].map(s => s.name));
    const look = (n: ts.Node): void => {
        if (ts.isPropertyAccessExpression(n) && ts.isIdentifier(n.expression) && words.has(n.expression.text) && isAsked(n)) {
            const from = spaces.get(checker.getSymbolAtLocation(n.expression)!), is = checker.getSymbolAtLocation(n.name);
            const made = is && is.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(is) : is;
            if (from && made && made.flags & (ts.SymbolFlags.Class | ts.SymbolFlags.Variable) && isMatchs(n)) {
                const said = n.getText(file);
                let name = all.get(said);
                if (!name) {
                    name = `${n.expression.text}_${n.name.text}`;
                    while (file.text.includes(name)) name += "_";
                    all.set(said, name);
                    names.set(name, said);
                }
                at.set(n, name);
            }
        }
        ts.forEachChild(n, look);
    };
    look(file);
    const imports = new Map([...at].map(([n, name]) => [name, `import { ${(n as ts.PropertyAccessExpression).name.text} as ${name} } from ${spaces.get(checker.getSymbolAtLocation((n as ts.PropertyAccessExpression).expression)!)};`]));
    return { at, names, imports: [...imports.values()].join(" ") };
}
