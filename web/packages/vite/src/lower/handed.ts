// What a chain hands on, `target?.hurt(this.next())`: JavaScript works it out only where there is a target, and Purr's
// `F(args) at target` before it asks.

import ts from "@typescript/typescript6";
import { runsAsRead } from "./accessors.js";

/** Whether what's handed on after a `?.` of the chain `node` ends does something (`runs`), or only reads more than is at hand. `gives`: whether a call only works something out. */
export function handedOn(checker: ts.TypeChecker, node: ts.Expression, gives: (call: ts.CallExpression) => boolean): "runs" | "reads" | null {
    if (!ts.isOptionalChain(node)) return null;
    const handed: ts.Expression[] = [];
    let after = 0;
    for (let at: ts.Expression = node; ts.isPropertyAccessExpression(at) || ts.isCallExpression(at) || ts.isElementAccessExpression(at); at = bare(at.expression)) {
        if (ts.isCallExpression(at)) handed.push(...at.arguments);
        if (ts.isElementAccessExpression(at)) handed.push(at.argumentExpression);
        if (at.questionDotToken) after = handed.length;
    }
    const given = handed.slice(0, after);
    return given.some(e => runs(checker, e, gives)) ? "runs" : given.every(e => atHand(checker, e)) ? null : "reads";
}

function bare(node: ts.Expression): ts.Expression {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node)) node = node.expression;
    return node;
}

function runs(checker: ts.TypeChecker, node: ts.Node, gives: (call: ts.CallExpression) => boolean): boolean {
    if (ts.isNewExpression(node) && !["Vec2", "Vec3", "Quat"].includes(checker.getTypeAtLocation(node).getSymbol()?.name ?? "")) return true;
    return ts.isCallExpression(node) && !gives(node) || ts.isPropertyAccessExpression(node) && runsAsRead(node) || !!ts.forEachChild(node, n => runs(checker, n, gives));
}

/** Whether `node` can be worked out where there is no target too, with nothing to go wrong: `3`, `n + 1`, `this.hp`, `Mode.Run`. */
function atHand(checker: ts.TypeChecker, node: ts.Expression): boolean {
    node = bare(node);
    if (ts.isPrefixUnaryExpression(node)) return atHand(checker, node.operand);
    if (ts.isBinaryExpression(node)) {
        return ![ts.SyntaxKind.SlashToken, ts.SyntaxKind.PercentToken].includes(node.operatorToken.kind) && atHand(checker, node.left) && atHand(checker, node.right);
    }
    if (ts.isPropertyAccessExpression(node)) {
        const on = node.expression, flags = ts.isIdentifier(on) ? checker.getSymbolAtLocation(on)?.flags ?? 0 : 0;
        return on.kind === ts.SyntaxKind.ThisKeyword || (flags & (ts.SymbolFlags.Enum | ts.SymbolFlags.Class | ts.SymbolFlags.Alias)) !== 0;
    }
    return ts.isLiteralExpression(node) || ts.isIdentifier(node) || ts.isArrowFunction(node)
        || [ts.SyntaxKind.ThisKeyword, ts.SyntaxKind.TrueKeyword, ts.SyntaxKind.FalseKeyword, ts.SyntaxKind.NullKeyword].includes(node.kind);
}
