// `a || b` and `a && b` where one of the two is taken, not whether they are true: JavaScript gives the first as it is where
// its truth settles it, and works out the second nowhere else. `||` is Purr's `??` of a first that is none where it's false.

import type { PType } from "./model.js";

const KINDS: ReadonlySet<PType["k"]> = new Set(["int", "float", "text", "bool", "enum", "navPathStatus", "navAvoidance", "navObstacleShape", "behaviorStatus"] as const);

/** Whether JavaScript may take a `type` for false though it is there: a number, a text, a boolean, an enum's value. */
export function isAsked(type: PType): boolean {
    return KINDS.has(type.k);
}

/** Whether a change of a `type` reaches it by any name it has: a list, a Map, an object. The match has one at each place. */
export function isKept(type: PType): boolean {
    return type.k === "list" || type.k === "map" || type.k === "set" || type.k === "struct" && !type.of.family;
}

const some = (name: string, type: string, no: string): string => `${type}? ${name}(${type}? x) { return x == null || ${no} ? null : x; }`;
const none = (name: string, type: string, no: string): string => `${type}? ${name}(${type} x) { return ${no} ? x : null; }`;

/** What is given on where JavaScript takes it for true (`purrSome`), and where it takes it for false (`purrNo`). */
export const TRUTH_SUPPORT: Readonly<Record<string, readonly string[]>> = {
    purrSomeInt: [some("purrSomeInt", "int", "x! == 0")],
    purrSomeFloat: [some("purrSomeFloat", "float", "x! == 0.0 || x! != x!")], // (NaN is equal to nothing)
    purrSomeText: [some("purrSomeText", "string", 'x! == ""')],
    purrSomeBool: [some("purrSomeBool", "bool", "!x!")],
    purrSomeEnum: [some("purrSomeEnum<T>", "T", "int(x!) == 0")],
    purrSomeKind: ["T? purrSomeKind<T>(T x) { return x.kind == 0 ? null : x; }"], // (An object of a class with a constructor, or none: `this.find(3) ?? new Slot()`)
    purrSomeEntity: ["T? purrSomeEntity<T>(World world, T x) { return world.Exists(x) ? x : null; }"], // `this.nearest() ?? this`
    purrMay: ["T? purrMay<T>(T? x) { return x; }"],
    purrNoInt: [none("purrNoInt", "int", "x == 0")],
    purrNoFloat: [none("purrNoFloat", "float", "x == 0.0 || x != x")],
    purrNoText: [none("purrNoText", "string", 'x == ""')],
    purrNoBool: [none("purrNoBool", "bool", "!x")],
    purrNoEnum: [none("purrNoEnum<T>", "T", "int(x) == 0")],
};
