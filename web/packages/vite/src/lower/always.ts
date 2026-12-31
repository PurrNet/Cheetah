// A value that always has one, asked whether it has: `this.hp ?? 100` is this.hp, and `this.hp === undefined` is false. The
// answer is known before the match only where TypeScript has it too: a field that is declared `hp!: i32` is undefined until
// it's set, where the match starts it at 0, and the match's none of a player is noPlayer, which is a value.

import ts from "@typescript/typescript6";
import { noneIn } from "./maybe.js";
import type { PType } from "./model.js";

/** What is a value from its start on, and nothing else: numbers, text, vectors, lists and plain objects. */
const KINDS: ReadonlySet<string> = new Set(["float", "int", "bool", "enum", "text", "vec2", "vec3", "int3", "quat", "struct", "list", "map", "set"]);

/** Whether `node`, whose value the match has as a `type`, is never undefined nor null, in the match and in TypeScript. */
export function alwaysThere(checker: ts.TypeChecker, options: ts.CompilerOptions, node: ts.Expression, type: PType): boolean {
    return KINDS.has(type.k) && !(type.k === "struct" && type.of.family) && noneIn(checker.getTypeAtLocation(node)) === null && !unsetAt(checker, options, node);
}

/** The declaration that `node` names where nothing says what it starts at: `hp!: i32;`, `let best!: i32;`. */
export function unsetAt(checker: ts.TypeChecker, options: ts.CompilerOptions, node: ts.Expression): ts.PropertyDeclaration | ts.VariableDeclaration | null {
    while (ts.isParenthesizedExpression(node) || ts.isNonNullExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)) node = node.expression;
    const made = checker.getSymbolAtLocation(ts.isPropertyAccessExpression(node) ? node.name : node)?.valueDeclaration;
    if (!made || !(ts.isPropertyDeclaration(made) || ts.isVariableDeclaration(made)) || made.initializer || made.getSourceFile().isDeclarationFile) return null;
    if (ts.isVariableDeclaration(made)) {
        const around = made.parent.parent;
        return (ts.isVariableStatement(around) || ts.isForStatement(around)) && (made.exclamationToken || !(options.strictNullChecks ?? options.strict)) ? made : null;
    }
    // (TypeScript sees to it that any other has a value once its constructor is over)
    const seen = (options.strictPropertyInitialization ?? options.strict) && (options.strictNullChecks ?? options.strict);
    return made.questionToken || !made.exclamationToken && seen || setByConstructor(checker, made) ? null : made;
}

/** Whether the constructor of the class that `field` is in sets it on a line of its own. */
export function setByConstructor(checker: ts.TypeChecker, field: ts.PropertyDeclaration): boolean {
    const symbol = checker.getSymbolAtLocation(field.name);
    return field.parent.members.some(m => ts.isConstructorDeclaration(m) && !!m.body?.statements.some(s => ts.isExpressionStatement(s) && ts.isBinaryExpression(s.expression)
        && s.expression.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isPropertyAccessExpression(s.expression.left)
        && s.expression.left.expression.kind === ts.SyntaxKind.ThisKeyword && checker.getSymbolAtLocation(s.expression.left.name) === symbol));
}

/** What the match starts a `type` at, as a message says it. */
export function startOf(type: PType): string {
    return type.k === "int" || type.k === "float" || type.k === "enum" ? "0" : type.k === "bool" ? "false" : type.k === "text" ? '""' : ["list", "map", "set", "struct"].includes(type.k) ? "empty" : "zero";
}
