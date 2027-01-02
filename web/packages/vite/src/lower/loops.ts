/**
 * Loops that the match has as another: `for (let i = 0, j = 9; i < j; i++, j--)`, whose variables and steps are lines of their
 * own then, and `continue outer;` of a loop with a name, which leaves the loops in it one by one (rewritten.ts).
 */
import ts from "@typescript/typescript6";
import { isAssignment } from "./lost.js";

/** The parts of `i++, j--`, in order. */
export function partsOf(e: ts.Expression | undefined): readonly ts.Expression[] {
    while (e && ts.isParenthesizedExpression(e)) e = e.expression;
    return !e ? [] : ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.CommaToken ? [...partsOf(e.left), ...partsOf(e.right)] : [e];
}

/**
 * Whether `e` is one that a loop has as its step: a variable's `i++`, `i += 2`. (A text's `line += "-"` and `this.at++` are lines of their own, and so
 * is `at = came.get(at)`, which may be undefined)
 */
export function isLoopStep(checker: ts.TypeChecker, e: ts.Expression): boolean {
    const set = ts.isBinaryExpression(e) && isAssignment(e.operatorToken.kind) && ts.isIdentifier(e.left) ? checker.getSymbolAtLocation(e.left) : undefined;
    return ts.isBinaryExpression(e) ? !!set && !(checker.getTypeAtLocation(e.left).flags & ts.TypeFlags.StringLike) && !mayBeNone(checker.getTypeOfSymbol(set))
        : (ts.isPrefixUnaryExpression(e) || ts.isPostfixUnaryExpression(e)) && ts.isIdentifier(e.operand) && (e.operator === ts.SyntaxKind.PlusPlusToken || e.operator === ts.SyntaxKind.MinusMinusToken);
}

/** Whether `type` may be undefined. */
export function mayBeNone(type: ts.Type): boolean {
    return type.isUnion() && type.types.some(t => t.flags & ts.TypeFlags.Undefined);
}

/** Whether `node` begins with other than one variable, or goes on by other than one step. */
export function isApart(checker: ts.TypeChecker, node: ts.ForStatement): boolean {
    const { initializer: first } = node, steps = partsOf(node.incrementor);
    return !!first && !(ts.isVariableDeclarationList(first) && first.declarations.length === 1) || steps.length > 1 || steps.some(s => !isLoopStep(checker, s));
}

/** The count of `Array(n).keys()`, which is 0, 1 and on to n - 1. */
export function countOf(e: ts.Expression): ts.Expression | null {
    const list = ts.isCallExpression(e) && !e.arguments.length && ts.isPropertyAccessExpression(e.expression) && e.expression.name.text === "keys" ? e.expression.expression : undefined;
    return list && isArrayOf(list) ? list.arguments![0]! : null;
}

/** Whether `e` is `Array(n)` or `new Array(n)`. */
export function isArrayOf(e: ts.Expression): e is ts.CallExpression | ts.NewExpression {
    return (ts.isCallExpression(e) || ts.isNewExpression(e)) && ts.isIdentifier(e.expression) && e.expression.text === "Array" && e.arguments?.length === 1 && !ts.isSpreadElement(e.arguments[0]!);
}

/** What `break` leaves. */
export function isLeft(node: ts.Node): boolean {
    return ts.isIterationStatement(node, false) || ts.isSwitchStatement(node);
}

/** The loop that `continue outer;` and `break outer;` name, or null where it's none or the name is no loop's. */
export function loopNamed(node: ts.BreakOrContinueStatement): ts.IterationStatement | null {
    const named = node.label && ts.findAncestor(node, n => ts.isLabeledStatement(n) && n.label.text === node.label!.text) as ts.LabeledStatement | undefined;
    return named ? loopOf(named) : null;
}

/** The loop that the label is of. */
export function loopOf(node: ts.LabeledStatement): ts.IterationStatement | null {
    return ts.isIterationStatement(node.statement, false) ? node.statement : null;
}
