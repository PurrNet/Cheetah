// A value that may be missing: `aim?: Vec3`, `best: number | null = null`, `size?: f32` in a struct. The match keeps it as
// Purr's `T?`, a value or nothing. TypeScript has two of nothing, null and undefined, which are equal to `==` and not to
// `===`: a place's type says which of the two it is without a value, so the match keeps only that it has none. A
// reference, a ray's hit and a class with subclasses name nothing by themselves, and need no `T?`.

import ts from "@typescript/typescript6";
import type { PType } from "./model.js";

/** What a value that may be missing is in TypeScript where it is: "either" where its type has both, which the match can't tell apart. */
export type None = "undefined" | "null" | "either";

/** What `T?` can be of. */
const VALUES: ReadonlySet<string> = new Set(["float", "int", "bool", "vec2", "vec3", "int3", "quat", "player", "enum", "text", "list", "map", "set", "struct", "shared",
                                             "navPathStatus", "navAvoidance", "navObstacleShape", "behaviorStatus", "bodyType", "carDrive", "audience", "visibilityGroup",
                                             "geoMesh", "geoBounds", "navMesh", "navPath", "navHit", "navNearest", "linkSettings"]);

/** Whether a value of `type` can say by itself that there is none: a reference that names nothing. */
export function namesNone(type: PType): boolean {
    return ["entity", "defined", "rayHit", "wheel", "agent", "obstacle", "link"].includes(type.k) || type.k === "struct" && !!type.of.family;
}

/** `type` where a value may be missing: null where nothing the match has can say so. */
export function orNone(type: PType, none: None): PType | null {
    if (type.k === "maybe" || namesNone(type)) return type;
    return VALUES.has(type.k) ? { k: "maybe", of: type, none } : null;
}

/** The type of the value that may be missing, and any other type as it is. */
export function valueOf(type: PType): PType {
    return type.k === "maybe" ? type.of : type;
}

/** What `type` has beside its value: undefined, null, both, or null where it always has one. */
export function noneIn(type: ts.Type): None | null {
    const parts = type.isUnion() ? type.types : [type], has = (flags: ts.TypeFlags) => parts.some(t => (t.flags & flags) !== 0);
    return said(has(ts.TypeFlags.Undefined | ts.TypeFlags.Void), has(ts.TypeFlags.Null));
}

/** ...a type as it's written: `Vec3 | null`. */
export function noneWritten(types: readonly ts.TypeNode[]): None | null {
    return said(types.some(t => t.kind === ts.SyntaxKind.UndefinedKeyword), types.some(t => ts.isLiteralTypeNode(t) && t.literal.kind === ts.SyntaxKind.NullKeyword));
}

function said(undefinedToo: boolean, nullToo: boolean): None | null {
    return undefinedToo && nullToo ? "either" : undefinedToo ? "undefined" : nullToo ? "null" : null;
}

/** `none`, of a place that may be left out too (`aim?: Vec3 | null`). */
export function orUndefined(none: None | null): None {
    return none === "null" || none === "either" ? "either" : "undefined";
}

/** What `node` is, written out: `null` or `undefined`. undefined where it's neither. */
export function nothing(node: ts.Expression): "null" | "undefined" | undefined {
    while (ts.isParenthesizedExpression(node) || ts.isAsExpression(node) || ts.isSatisfiesExpression(node)) node = node.expression;
    return node.kind === ts.SyntaxKind.NullKeyword ? "null" : ts.isIdentifier(node) && node.text === "undefined" ? "undefined" : undefined;
}

/** How code asks for a value that is `none` where it's missing: `=== undefined`, or `== null`, which is both. */
export function asks(none: None, equal: boolean): string {
    return none === "either" ? `${equal ? "==" : "!="} null` : `${equal ? "===" : "!=="} ${none}`;
}

/** The type of what may be left out, `aim?: Vec3`: null where the match can't say so of `type`. */
export function leftOut(type: PType): PType | null {
    return type.k === "maybe" ? { ...type, none: orUndefined(type.none) } : orNone(type, "undefined");
}
