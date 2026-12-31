// `this.best ?? "none"` where only its text is taken, in a template or joined to a string: each side is shown by itself, so
// the two need no type in common.

import ts from "@typescript/typescript6";
import { nothing } from "./maybe.js";

/** A `??` or a `?:`, without the parentheses around it. */
export type Either = ts.ConditionalExpression | ts.BinaryExpression;

/** `node` where it's a `??` or a `?:` whose sides are of two kinds that text shows: a number and a string. */
export function eitherShown(checker: ts.TypeChecker, node: ts.Expression): Either | null {
    const either = eitherOf(node);
    if (!either) return null;
    const kinds = kindsOf(checker, either);
    return kinds.size > 1 && !kinds.has("other") ? either : null;
}

function eitherOf(node: ts.Expression): Either | null {
    while (ts.isParenthesizedExpression(node)) node = node.expression;
    return ts.isConditionalExpression(node) || ts.isBinaryExpression(node) && node.operatorToken.kind === ts.SyntaxKind.QuestionQuestionToken ? node : null;
}

/** What `node` can be but undefined and null: a "string", a "number", a "boolean", or an "other", which text can't show. */
function kindsOf(checker: ts.TypeChecker, node: ts.Expression): Set<string> {
    if (nothing(node)) return new Set();
    const either = eitherOf(node);
    if (either) {
        const [one, other] = ts.isConditionalExpression(either) ? [either.whenTrue, either.whenFalse] : [either.left, either.right];
        return new Set([...kindsOf(checker, one), ...kindsOf(checker, other)]);
    }
    const type = checker.getTypeAtLocation(node), found = new Set<string>();
    for (const { flags } of type.isUnion() ? type.types : [type]) {
        if (flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Null)) continue;
        found.add(flags & ts.TypeFlags.StringLike ? "string" : flags & ts.TypeFlags.NumberLike ? "number" : flags & ts.TypeFlags.BooleanLike ? "boolean" : "other");
    }
    return found;
}
