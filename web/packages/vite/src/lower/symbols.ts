// The symbol of a class's member, by which the lowering knows one place from another. TypeScript gives `this.near!.gaps` another
// symbol than `this.gaps` where it works out the type of `gaps = [1, 2];`, so a change by the one name was none of the other's.

import ts from "@typescript/typescript6";
import { oneField } from "./again.js";

const single = new WeakSet<ts.TypeChecker>();

/** `checker`, with one symbol for each member of a class, and for a field that classes under it declare again. */
export function oneEach(checker: ts.TypeChecker): ts.TypeChecker {
    if (single.has(checker)) return checker;
    single.add(checker);
    const symbolAt = checker.getSymbolAtLocation.bind(checker);
    checker.getSymbolAtLocation = node => {
        const symbol = symbolAt(node), made = symbol && symbol.flags & ts.SymbolFlags.Transient ? symbol.valueDeclaration : undefined;
        // (A class with a type of its own to fill in, Box<T>, has members of other types in each)
        return made && (ts.isClassElement(made) && ts.isClassDeclaration(made.parent) && !made.parent.typeParameters || ts.isParameter(made))
            ? (made as { symbol?: ts.Symbol }).symbol ?? symbol : symbol;
    };
    return oneField(checker);
}
