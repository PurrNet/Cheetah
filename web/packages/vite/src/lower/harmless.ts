// What does nothing: the members of TypeScript's own types and of Cheetah's that only give a value, so that it's the same
// whether they're called or not. It's one list, by each member's full name, and all that isn't in it is taken to do
// something: a call of it that comes to no line is said (PUR0001), it keeps its place among other calls, and it's worked
// out once. The game's own methods are never in it: their code is read (Code.changesMatch). A member goes in when it changes
// nothing at all, its own next answer included: Math.random gives another each time, so it isn't here.
// (web/tests/effects_coverage.mjs: each name is a member there is, and one that nobody listed does something.)

import ts from "@typescript/typescript6";
import { OWN_FILE } from "./classes.js";
import { isEffect } from "./lost.js";

const LIST = "at concat entries every filter find findIndex findLast findLastIndex flat includes indexOf join keys lastIndexOf map reduce reduceRight slice some toReversed toSorted toSpliced toString values with";

const HARMLESS: Readonly<Record<string, string>> = {
    Math: "abs acos acosh asin asinh atan atan2 atanh cbrt ceil clz32 cos cosh exp expm1 floor fround hypot imul log log10 log1p log2 max min pow round sign sin sinh sqrt tan tanh trunc",
    Array: LIST,
    ReadonlyArray: LIST,
    ArrayConstructor: "isArray",
    Map: "entries get has keys values",
    ReadonlyMap: "entries get has keys values",
    Set: "entries has keys values",
    ReadonlySet: "entries has keys values",
    String: "at charAt charCodeAt codePointAt concat endsWith includes indexOf lastIndexOf localeCompare normalize padEnd padStart repeat replace replaceAll slice split startsWith substring toLowerCase toString toUpperCase trim trimEnd trimStart valueOf",
    StringConstructor: "()",
    Number: "toExponential toFixed toPrecision toString valueOf",
    NumberConstructor: "isFinite isInteger isNaN isSafeInteger",
    Boolean: "valueOf",
    Object: "toString valueOf",
    Vec2: "add distance div dot equals hash length lengthSq lerp mul neg normalized scale sub toString",
    Vec3: "add cross distance div dot equals hash length lengthSq lerp moveTowards mul neg normalized scale sub toString",
    Quat: "axisAngle equals euler forward hash inverse lookRotation mul rotate toString",
    PurrAnimator: "stringToHash",
    Simulated: "findAll",
    DefinedEntity: "findAll",
};

/** Those a `new` of only makes a value. */
const MADE = `Array Map Set Vec2 Vec3 Quat Int3 PurrAnimator PurrNavMeshAgent PurrNavMeshObstacle PlayerCamera Audience
    Geometry.Mesh Geometry.Bounds Navigation.NavMesh
    Physics2D.Body Physics2D.BoxCollider Physics2D.CapsuleCollider Physics2D.ChainCollider Physics2D.CircleCollider Physics2D.PolygonCollider Physics2D.SegmentCollider Physics2D.TilemapCollider
    Physics3D.Body Physics3D.BoxCollider Physics3D.CapsuleCollider Physics3D.Car Physics3D.CharacterController Physics3D.HullCollider Physics3D.MeshCollider Physics3D.SphereCollider Physics3D.WheelCollider`;

const members = new Set(Object.entries(HARMLESS).flatMap(([type, names]) => names.split(" ").map(name => `${type}.${name}`)));
const made = new Set(MADE.split(/\s+/));

/** Every name listed, for the test that there is one. */
export const harmlessNames: readonly string[] = [...members, ...[...made].map(name => `new ${name}`)];

const LIBRARY = /(?:^|[\\/])lib\.(?:[\w-]+\.)*d\.ts$/;

/** `Physics3D.Body` of what a declaration of TypeScript's own or Cheetah's is in, with its name. */
export function fullName(declaration: ts.Node): string | null {
    const file = declaration.getSourceFile();
    if (!file.isDeclarationFile && !OWN_FILE.test(file.fileName) || !LIBRARY.test(file.fileName) && !OWN_FILE.test(file.fileName)) return null;
    const names: string[] = [];
    for (let at: ts.Node = declaration; !ts.isSourceFile(at); at = at.parent) {
        if ((ts.isClassLike(at) || ts.isInterfaceDeclaration(at) || ts.isModuleDeclaration(at) || ts.isFunctionLike(at)) && at.name) names.unshift(at.name.getText());
        else if (ts.isCallSignatureDeclaration(at)) names.unshift("()");
    }
    return names.join(".");
}

/** Whether making one of the game's own class runs nothing: it has no constructor, and what its fields start with calls nothing. */
function onlyFields(checker: ts.TypeChecker, its: ts.ClassLikeDeclaration): boolean {
    const acts = (node: ts.Node): boolean => isEffect(node) && !((ts.isCallExpression(node) || ts.isNewExpression(node)) && isHarmless(checker, node))
        || !ts.isFunctionLike(node) && !!ts.forEachChild(node, n => acts(n) || undefined);
    if (its.members.some(m => ts.isConstructorDeclaration(m) || ts.isPropertyDeclaration(m) && !!m.initializer && acts(m.initializer))) return false;
    const from = its.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
    const base = from && checker.getTypeAtLocation(from).getSymbol()?.declarations?.find(ts.isClassLike);
    return !from || !!base && (!!fullName(base) || onlyFields(checker, base));
}

/** Whether a call, or a `new`, is of a member on the list. */
export function isHarmless(checker: ts.TypeChecker, node: ts.CallExpression | ts.NewExpression): boolean {
    if (ts.isNewExpression(node)) {
        const symbol = checker.getSymbolAtLocation(node.expression), at = symbol && symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol;
        const its = at?.declarations?.find(d => !ts.isVariableDeclaration(d)) ?? at?.declarations?.[0], name = its && fullName(its);
        return name ? made.has(name) : !!its && ts.isClassLike(its) && onlyFields(checker, its);
    }
    const declaration = checker.getResolvedSignature(node)?.declaration, name = declaration && fullName(declaration);
    return !!name && members.has(name);
}
