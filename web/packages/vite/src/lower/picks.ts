// Loops over some of a list's objects, or over them in another order: `for (const p of this.ps.filter(p => p.hp > 1)) p.hp -= 2;`.
// In TypeScript those are the list's own objects. The match keeps values, so what such a loop changes is changed in the list: it
// goes over the places the ones it picks have there, worked out before its first turn as TypeScript does.

import ts from "@typescript/typescript6";
import { bare } from "./changes.js";
import { returnsOf, written } from "./sharing.js";

/** The methods of a list that give some of what it has or another order of it, and nothing else. */
export const REORDERS: ReadonlySet<string> = new Set(["filter", "slice", "sort", "toSorted", "reverse", "toReversed"]);

/** ...that are given a function which has one of its objects first, and then the place of that. */
export const EACH: ReadonlySet<string> = new Set(["filter", "some", "every", "find", "findIndex", "map"]);

export interface Picks {
    /** The list whose objects they are: `this.ps` of `[...this.ps].sort(...).slice(0, 3)`. */
    readonly of: ts.Expression;
    /** What picks them, in the order it runs: the calls of `sort` and `slice`. */
    readonly steps: readonly ts.CallExpression[];
}

/** What a list written in its line has: an object by its place, or each of another list's. */
export interface Part {
    readonly of: ts.Expression;
    readonly each: boolean;
}

/** What `[this.a, ...this.ps]` has, each by where `heldAt` says it's kept. Null for any other list, and for one with something that no place keeps. */
export function partsOf(e: ts.Expression, heldAt: (e: ts.Expression) => ts.Expression | null): Part[] | null {
    const list = bare(e), parts: Part[] = [];
    if (!ts.isArrayLiteralExpression(list)) return null;
    for (const one of list.elements) {
        const of = heldAt(ts.isSpreadElement(one) ? one.expression : one);
        if (!of) return null;
        parts.push({ of, each: ts.isSpreadElement(one) });
    }
    return parts;
}

/** What a list written in its line has its objects from, `this.a` and `this.ps` of `[this.a, ...this.ps]`. Null for any other expression. */
export function sourcesOf(e: ts.Expression): ts.Expression[] | null {
    const list = bare(e);
    return ts.isArrayLiteralExpression(list) ? list.elements.map(one => ts.isSpreadElement(one) ? one.expression : one) : null;
}

/** The Map whose pairs or values `e` is a new list of, where that is one: `this.byId` of `[...this.byId]`, `[...this.byId.values()]` and `Array.from(this.byId.entries())`. */
export function mapCopied(e: ts.Expression): { readonly target: ts.Expression; readonly mode: "entries" | "values" } | null {
    const list = bare(e), one = ts.isArrayLiteralExpression(list) && list.elements.length === 1 ? list.elements[0]! : null;
    const from = one && ts.isSpreadElement(one) ? one.expression : ts.isCallExpression(list) && list.arguments.length === 1 && list.expression.getText() === "Array.from" ? list.arguments[0]! : null;
    if (!from) return null;
    const on = bare(from), by = ts.isCallExpression(on) && !on.arguments.length && ts.isPropertyAccessExpression(on.expression) ? on.expression : null, mode = by?.name.text;
    return by && (mode === "entries" || mode === "values") ? { target: by.expression, mode } : { target: from, mode: "entries" };
}

/** Whether `e` is `null` or `undefined`. */
export function isNothing(e: ts.Expression): boolean {
    e = bare(e);
    return e.kind === ts.SyntaxKind.NullKeyword || ts.isIdentifier(e) && e.text === "undefined";
}

/** What `e` gives but for what it says nothing by: `this.ps.find(...)` of `this.ps.find(...) ?? null`. */
export function orNothing(e: ts.Expression): ts.Expression {
    const at = bare(e);
    return ts.isBinaryExpression(at) && at.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken && isNothing(at.right) ? at.left : e;
}

/** The list one of whose own objects `e` gives: `this.ps` of `[...this.ps].sort(...)[0]!` and `this.ps.reduce((a, b) => a.hp > b.hp ? a : b)`. Null for an element of a list itself, which its index says, and for any other. */
export function listPicked(e: ts.Expression): ts.Expression | null {
    e = bare(e);
    if (ts.isElementAccessExpression(e)) return e.questionDotToken ? null : pickOf(e.expression)?.of ?? null;
    if (!ts.isCallExpression(e) || !ts.isPropertyAccessExpression(e.expression) || ts.isOptionalChain(e)) return null;
    const { name: { text }, expression: on } = e.expression, of = pickOf(on)?.of ?? null, [f, start] = e.arguments;
    if (text === "find" && e.arguments.length === 1 || (text === "pop" || text === "shift") && !f) return of;
    if (text !== "reduce" || !f || !givesOne(f)) return null;
    const list = of ?? bare(on), from = start && bare(start);
    return !from || isNothing(from) || ts.isElementAccessExpression(from) && written(from.expression) === written(list) ? list : null;
}

/** Whether a `reduce`'s function gives one of the two it has each time: `(a, b) => a.hp > b.hp ? a : b`. */
export function givesOne(written: ts.Expression): boolean {
    const f = bare(written);
    if (!ts.isArrowFunction(f) || f.parameters.length < 2) return false;
    const names = f.parameters.slice(0, 2).map(p => ts.isIdentifier(p.name) ? p.name.text : null);
    const is = (e: ts.Expression): boolean => {
        e = bare(e);
        return ts.isConditionalExpression(e) ? is(e.whenTrue) && is(e.whenFalse) : ts.isIdentifier(e) && names.includes(e.text);
    };
    const given = returnsOf(f);
    return given.length > 0 && given.every(is);
}

const placed = new WeakMap<ts.Expression, ts.ElementAccessExpression>(), by = new WeakMap<ts.Expression, ts.Expression>();

/** The place in `list` of the one that `pick` gives, as an element of it whose index is what finds `pick` (pickedBy). */
export function placeIn(list: ts.Expression, pick: ts.Expression): ts.ElementAccessExpression {
    let place = placed.get(pick);
    if (!place) {
        const at = <T extends ts.Expression>(made: T, parent: ts.Node): T => Object.assign(ts.setOriginalNode(ts.setTextRange(made, pick), pick), { parent });
        const index = ts.factory.createVoidExpression(pick);
        placed.set(pick, place = at(ts.factory.createElementAccessExpression(list, index), pick.parent));
        at(index, place);
        by.set(place, pick);
    }
    return place;
}

/** What finds the object whose place `e` is (placeIn). Null for a place that the code says itself. */
export function pickedBy(e: ts.Expression): ts.Expression | null {
    return by.get(e) ?? null;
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
