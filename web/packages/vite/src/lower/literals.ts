// Types that say which values there are: `"idle" | "run"`, `-1 | 0 | 1`, `keyof typeof SPEEDS`, an enum of texts. The match keeps the value
// itself, a text or a number, so all that is done with one is what it is with any other text or number.

import ts from "@typescript/typescript6";
import { BOOL, FLOAT, INT, TEXT, type PType } from "./model.js";

/** Whether all that `type` can be is of `flags`. */
export function isAll(type: ts.Type, flags: ts.TypeFlags): boolean {
    return type.isUnion() ? type.types.every(t => isAll(t, flags)) : (type.flags & flags) !== 0;
}

/** What the list that `type` writes holds: `i32[]`, `readonly i32[]`, `ReadonlyArray<i32>`. */
export function listed(type: ts.TypeNode): ts.TypeNode | undefined {
    while (ts.isParenthesizedTypeNode(type) || ts.isTypeOperatorNode(type) && type.operator === ts.SyntaxKind.ReadonlyKeyword) type = type.type;
    if (ts.isArrayTypeNode(type)) return type.elementType;
    return ts.isTypeReferenceNode(type) && /^(?:Readonly)?Array$/.test(type.typeName.getText()) ? type.typeArguments?.[0] : undefined;
}

/** What the match keeps one of `type`'s values as. Undefined where not all of them are of one kind. `enumOf`: the enum that a member's symbol is of. */
export function literalType(type: ts.Type, enumOf: (symbol: ts.Symbol | undefined) => PType | undefined): PType | undefined {
    if (isAll(type, ts.TypeFlags.BooleanLike)) return BOOL;
    if (isAll(type, ts.TypeFlags.StringLike)) return TEXT;
    if (isAll(type, ts.TypeFlags.EnumLike)) { // Walk.Slow | Walk.Fast
        const of = new Set((type.isUnion() ? type.types : [type]).map(t => enumOf(t.getSymbol())).map(e => e?.k === "enum" ? e.of : undefined)), [only] = of;
        if (of.size === 1 && only) return { k: "enum", of: only };
    }
    const values = type.isUnion() ? type.types : [type];
    if (!isAll(type, ts.TypeFlags.NumberLiteral)) return undefined; // (Plain number doesn't say whether it's an i32)
    return values.every(t => t.isNumberLiteral() && Number.isInteger(t.value) && Math.abs(t.value) < 2 ** 31) ? INT : FLOAT;
}
