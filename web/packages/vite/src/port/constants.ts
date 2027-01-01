// What a line says by itself, wherever it's read: `8`, `-TILE / 2`, `SIZES.SHIP.WIDE`, `"hero"`.

import ts from "@typescript/typescript6";
import type { Calls } from "./calls.js";
import { bare } from "./draws.js";

const deep = 20; // More than any constant is made of others

export type Value = number | string | boolean | null;

export class Constants {
    constructor(private readonly checker: ts.TypeChecker, private readonly calls: Calls) {}

    /** The number, text or yes or no that `e` is in every game. Null where that isn't known. `known`: what the one who asks knows of a part of it. */
    of(e: ts.Expression, known: (e: ts.Expression) => Value = () => null, left = deep): Value {
        e = bare(e);
        if (!left) return null;
        const own = known(e);
        if (own !== null) return own;
        if (ts.isNumericLiteral(e)) return Number(e.text);
        if (ts.isStringLiteralLike(e)) return e.text;
        if (e.kind === ts.SyntaxKind.TrueKeyword || e.kind === ts.SyntaxKind.FalseKeyword) return e.kind === ts.SyntaxKind.TrueKeyword;
        if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.MinusToken) {
            const of = this.of(e.operand, known, left - 1);
            return typeof of === "number" ? -of : null;
        }
        if (ts.isBinaryExpression(e)) {
            const [a, b] = [this.of(e.left, known, left - 1), this.of(e.right, known, left - 1)];
            if (typeof a !== "number" || typeof b !== "number") return null;
            switch (e.operatorToken.kind) {
                case ts.SyntaxKind.PlusToken: return a + b;
                case ts.SyntaxKind.MinusToken: return a - b;
                case ts.SyntaxKind.AsteriskToken: return a * b;
                case ts.SyntaxKind.SlashToken: return a / b;
                default: return null;
            }
        }
        const made = this.made(e, left);
        return !made ? null : ts.isEnumMember(made) ? this.checker.getConstantValue(made) ?? null : this.of(made, undefined, left - 1);
    }

    /** What the variable that `e` names is given, or the object's that is one: `SIZES.SHIP`. Null where a line gives it something else later. */
    private made(e: ts.Expression, left: number): ts.Expression | ts.EnumMember | null {
        e = bare(e);
        if (!left || !ts.isIdentifier(e) && !ts.isPropertyAccessExpression(e)) return null;
        let symbol = this.checker.getSymbolAtLocation(ts.isIdentifier(e) ? e : e.name);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = this.checker.getAliasedSymbol(symbol);
        const made = symbol?.valueDeclaration, isSet = () => this.calls.puts(symbol!).length > 0;
        if (ts.isIdentifier(e)) return made && ts.isVariableDeclaration(made) && made.initializer && !isSet() ? made.initializer : null;
        if (made && ts.isEnumMember(made)) return made;
        if (made && ts.isPropertyDeclaration(made)) return made.initializer && ts.getCombinedModifierFlags(made) & ts.ModifierFlags.Static && !isSet() ? made.initializer : null;
        const of = this.made(e.expression, left - 1), list = of && !ts.isEnumMember(of) ? bare(of) : null;
        const has = list && ts.isObjectLiteralExpression(list) ? list.properties.find(p => p.name?.getText() === (e as ts.PropertyAccessExpression).name.text) : undefined;
        return has && ts.isPropertyAssignment(has) && !(made && isSet()) ? has.initializer : null;
    }
}
