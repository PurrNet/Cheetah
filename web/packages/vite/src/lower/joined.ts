/**
 * Types and values written as others and more: `interface Gun extends Item`, `type Gun = Item & { shots: i32 }` and
 * `{ ...slot, count: 1 }`. The match has each as one struct with every field.
 */
import ts from "@typescript/typescript6";

type Fields = Map<string, ts.TypeElement>;

/** A type that can't be a part of another, or a field that two parts have as different types. */
export type Unread = { at: ts.Node; what: string; twice?: true };

/** Every field `node` has, its own and those of the types it's made of, or what of it can't be read. */
export function fieldsOf(checker: ts.TypeChecker, node: ts.TypeAliasDeclaration | ts.InterfaceDeclaration): readonly ts.TypeElement[] | Unread {
    const seen = new Set<ts.Node>();
    let unread: Unread | null = null;
    const typed = (field: ts.PropertySignature) => field.type?.getText().replace(/\s+/g, ""); // (i32 and f32 are one to TypeScript)
    const written = (members: readonly ts.TypeElement[]): Fields => new Map(members.map(m => [m.name?.getText() ?? `[${m.pos}]`, m]));
    // `Item & { count: i32 }`: a value is both, so a field that one of them says is there is there
    const both = (all: Fields, more: Fields): Fields => {
        for (const [name, m] of more) {
            const had = all.get(name);
            if (had && ts.isPropertySignature(had) && ts.isPropertySignature(m)) {
                if (typed(had) !== typed(m)) unread ??= { at: node.name, what: name, twice: true };
                if (!had.questionToken) continue;
            }
            all.set(name, m);
        }
        return all;
    };
    const named = (name: ts.Node, args: readonly ts.Node[] | undefined, at: ts.Node): Fields => {
        let symbol = checker.getSymbolAtLocation(name);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
        const made = symbol?.declarations?.length === 1 ? symbol.declarations[0]! : null;
        if (made && !args?.length && (ts.isInterfaceDeclaration(made) || ts.isTypeAliasDeclaration(made)) && !made.typeParameters?.length
            && !made.getSourceFile().isDeclarationFile) return of(made);
        unread ??= { at, what: at.getText() };
        return new Map();
    };
    const type = (t: ts.TypeNode): Fields => {
        while (ts.isParenthesizedTypeNode(t)) t = t.type;
        if (ts.isTypeLiteralNode(t)) return written(t.members);
        if (ts.isIntersectionTypeNode(t)) return t.types.map(type).reduce(both, new Map());
        if (ts.isTypeReferenceNode(t)) return named(t.typeName, t.typeArguments, t);
        unread ??= { at: t, what: t.getText() };
        return new Map();
    };
    const of = (made: ts.TypeAliasDeclaration | ts.InterfaceDeclaration): Fields => {
        if (seen.has(made)) return new Map(); // (What is made of itself is TypeScript's to say, and what two parts are made of is the same)
        seen.add(made);
        if (ts.isTypeAliasDeclaration(made)) return type(made.type);
        const all: Fields = new Map();
        for (const base of made.heritageClauses?.flatMap(h => [...h.types]) ?? []) both(all, named(base.expression, base.typeArguments, base));
        for (const [name, m] of written(made.members)) all.set(name, m); // (Its own says more of a base's: `kind: Kind.Gun`)
        return all;
    };
    const all = of(node);
    return unread ?? [...all.values()];
}

/** Whether `{ ...slot, count: 1 }` has every field it names in `fields`: it's another of what slot is. */
export function onlyHas(node: ts.ObjectLiteralExpression, fields: readonly { name: string }[]): boolean {
    return node.properties.every(p => ts.isSpreadAssignment(p) || !!p.name && fields.some(f => f.name === p.name!.getText()));
}
