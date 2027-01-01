// What a line or a loop has in a variable of its own first, as it changes that: `[...this.units].sort(byHp)[0]!.hp = 1;` is read as
// `{ const given1 = [...this.units].sort(byHp)[0]!; given1.hp = 1; }`, and `for (const unit of this.make(3)) unit.hp = 1;` as a loop over given1.
// JavaScript works it out before anything else in the line or the loop too.

import ts from "@typescript/typescript6";
import { bare, CHANGES } from "./changes.js";
import { listPicked, pickOf } from "./picks.js";
import { isAssignment } from "./lost.js";

/** The object that the line `node` changes, where it's one that a list's `sort`, `filter` or `reduce` picks. */
export function pickedBy(node: ts.ExpressionStatement): ts.Expression | null {
    const line = bare(node.expression), set = placeSet(line);
    if (!set && !ts.isCallExpression(line)) return null;
    let at = set ?? (line as ts.CallExpression).expression;
    for (;;) {
        at = bare(at);
        if (!ts.isPropertyAccessExpression(at) && !ts.isElementAccessExpression(at)) return null;
        at = at.expression;
        if (listPicked(at) || isAt(bare(at))) return at;
    }
}

/** `[...this.units].sort(byHp).at(-1)` */
function isAt(e: ts.Expression): boolean {
    return ts.isCallExpression(e) && ts.isPropertyAccessExpression(e.expression) && !e.expression.questionDotToken && e.expression.name.text === "at" && !!pickOf(e.expression.expression);
}

/** What `e` sets: `unit.hp` of `unit.hp = 1`, `unit.hp += 1` and `unit.hp++`. */
function placeSet(e: ts.Node): ts.Expression | null {
    if (ts.isBinaryExpression(e)) return isAssignment(e.operatorToken.kind) ? e.left : null;
    return (ts.isPrefixUnaryExpression(e) || ts.isPostfixUnaryExpression(e)) && (e.operator === ts.SyntaxKind.PlusPlusToken || e.operator === ts.SyntaxKind.MinusMinusToken) ? e.operand : null;
}

/** Whether `list` is a new list of new objects: one written there, what `map` gives, or what a method of the game does (`isOwn`). */
export function isMade(list: ts.Expression, isOwn: (call: ts.CallExpression) => boolean): boolean {
    const e = bare(list), of = pickOf(e)?.of;
    if (of && of !== list) return isMade(of, isOwn);
    if (ts.isArrayLiteralExpression(e)) return e.elements.length > 0 && e.elements.every(x => ts.isObjectLiteralExpression(bare(x)) || ts.isArrayLiteralExpression(bare(x)) || ts.isNewExpression(bare(x)));
    if (!ts.isCallExpression(e)) return false;
    const on = ts.isPropertyAccessExpression(e.expression) ? e.expression : null;
    return on?.name.text === "map" || on && (on.name.text === "sort" || on.name.text === "reverse") && isMade(on.expression, isOwn) || isOwn(e);
}

/** Whether a line in `body` changes what one of the variables `names` has, or calls a method of it that may: `unit.hp--`, `unit.tags.push(1)`, `unit.hit()`. */
export function changesIn(body: ts.Node, names: ReadonlySet<ts.Symbol>, checker: ts.TypeChecker): boolean {
    const isOf = (e: ts.Expression): boolean => {
        e = bare(e);
        return ts.isPropertyAccessExpression(e) || ts.isElementAccessExpression(e) ? isOf(e.expression) : ts.isIdentifier(e) && names.has(checker.getSymbolAtLocation(e)!);
    };
    const visit = (n: ts.Node): boolean => {
        const set = placeSet(n), to = set && bare(set);
        if (to && !ts.isIdentifier(to) && isOf(to)) return true;
        if (ts.isCallExpression(n) && ts.isPropertyAccessExpression(n.expression) && isOf(n.expression.expression)
            && (CHANGES.has(n.expression.name.text) || !checker.getResolvedSignature(n)?.declaration?.getSourceFile().isDeclarationFile)) return true;
        return !!ts.forEachChild(n, visit);
    };
    return visit(body);
}
