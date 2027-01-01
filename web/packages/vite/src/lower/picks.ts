// Loops over some of a list's objects, or over them in another order: `for (const p of this.ps.filter(p => p.hp > 1)) p.hp -= 2;`.
// In TypeScript those are the list's own objects. The match keeps values, so what such a loop changes is changed in the list: it
// goes over the places the ones it picks have there, worked out before its first turn as TypeScript does.

import ts from "@typescript/typescript6";
import { bare } from "./sharing.js";

/** The methods of a list that give some of what it has or another order of it, and nothing else. */
export const REORDERS: ReadonlySet<string> = new Set(["filter", "slice", "sort", "toSorted", "reverse", "toReversed"]);

export interface Picks {
    /** The list whose objects they are: `this.ps` of `[...this.ps].sort(...).slice(0, 3)`. */
    readonly of: ts.Expression;
    /** What picks them, in the order it runs: the calls of `sort` and `slice`. */
    readonly steps: readonly ts.CallExpression[];
}

/** What `e` picks of another list. Null where it's that list itself, as it is after a `sort` of its own, and for any other list. */
export function pickOf(e: ts.Expression): Picks | null {
    const steps: ts.CallExpression[] = [];
    let isNew = false, inPlace = false;
    for (let at = bare(e); ;) {
        if (ts.isAsExpression(at) || ts.isSatisfiesExpression(at)) at = bare(at.expression);
        else if (ts.isArrayLiteralExpression(at)) {
            const [only, more] = at.elements;
            if (!only || more || !ts.isSpreadElement(only)) return null;
            isNew = true;
            inPlace = false;
            at = bare(only.expression);
        } else if (ts.isCallExpression(at) && ts.isPropertyAccessExpression(at.expression) && REORDERS.has(at.expression.name.text) && !ts.isOptionalChain(at)) {
            const own = at.expression.name.text === "sort" || at.expression.name.text === "reverse";
            steps.unshift(at);
            inPlace = own;
            isNew ||= !own;
            at = bare(at.expression.expression);
        } else return isNew && !inPlace ? { of: at, steps } : null;
    }
}
