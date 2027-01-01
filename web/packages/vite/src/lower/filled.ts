/** What `new Map([["low", 1], ["high", 9]])` starts with. */
import ts from "@typescript/typescript6";
import { bare } from "./changes.js";

/** A key of a new Map, and what it has there. */
export type Pair = readonly [key: ts.Expression, value: ts.Expression];

/** The pairs that `items` are, `["low", 1], ["high", 9]`. Null where one isn't written as a pair. `literal`: what an item is, where it may be a name. */
export function pairsIn(items: readonly ts.Expression[], literal: (e: ts.Expression) => ts.Expression | undefined = bare): readonly Pair[] | null {
    const pairs: Pair[] = [];
    for (const item of items) {
        const at = literal(item), [key, value, more] = at && ts.isArrayLiteralExpression(at) ? at.elements : [];
        if (!key || !value || more || [key, value].some(e => ts.isSpreadElement(e) || ts.isOmittedExpression(e))) return null;
        pairs.push([key, value]);
    }
    return pairs;
}

/** What `node`, a `new Map(...)`, is written with. Null for a copy and for an empty one. */
export function pairsOf(node: ts.NewExpression): readonly Pair[] | null {
    const [of, more] = node.arguments ?? [], list = of && !more ? bare(of) : undefined;
    return list && ts.isArrayLiteralExpression(list) && ts.isIdentifier(node.expression) && node.expression.text === "Map" ? pairsIn(list.elements) : null;
}
