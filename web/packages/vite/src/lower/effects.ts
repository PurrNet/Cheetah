// What an expression does beside giving its value: `items[i++]`, `while ((n = next()) > 0)`.

import ts from "@typescript/typescript6";
import type { PType } from "./model.js";

/** The place that `n` itself writes: an assignment's, or that of a `++` or a `--`. */
export function writes(n: ts.Node): ts.Expression | null {
    if (ts.isBinaryExpression(n)) {
        const op = n.operatorToken.kind;
        return op >= ts.SyntaxKind.FirstAssignment && op <= ts.SyntaxKind.LastAssignment ? n.left : null;
    }
    return (ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n))
        && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken) ? n.operand : null;
}

/** Whether a part of `node` writes a place, so that working it out twice isn't the same as once. */
export function writesIn(node: ts.Node): boolean {
    return !!writes(node) || !!ts.forEachChild(node, writesIn);
}

/** The kinds of values an assignment in a line gives on: those that are copied whole wherever they go, in TypeScript as in the match. */
export const VALUES: ReadonlySet<PType["k"]> = new Set(["bool", "int", "float", "text", "vec2", "vec3", "quat", "enum", "player", "entity"] as const);

/** Functions of an assignment in a line, whose place Purr finds before it works out the value, as JavaScript does. */
export const WRITES_SUPPORT: Readonly<Record<string, readonly string[]>> = {
    purrSet: ["T purrSet<T>(mut T to, T value) { to = value; return value; }"],
    purrSetMaybe: ["T? purrSetMaybe<T>(mut T? to, T? value) { to = value; return value; }"],
    purrSetAt: ["T purrSetAt<T>(mut List<T> of, int at, T value) { of[at] = value; return value; }"],
    // (`this.queue.shift() ?? 0`: the one it took out, or none where there was none)
    purrPop: ["T? purrPop<T>(mut List<T> of) { if (of.count == 0) return null; var it = of[of.count - 1]; of.RemoveAt(of.count - 1); return it; }"],
    purrPopOr: ["T purrPopOr<T>(mut List<T> of) { if (of.count == 0) return default; var it = of[of.count - 1]; of.RemoveAt(of.count - 1); return it; }"],
    purrShift: ["T? purrShift<T>(mut List<T> of) { if (of.count == 0) return null; var it = of[0]; of.RemoveAt(0); return it; }"],
    purrShiftOr: ["T purrShiftOr<T>(mut List<T> of) { if (of.count == 0) return default; var it = of[0]; of.RemoveAt(0); return it; }"],
    // (`this.hand.push(...this.deck.splice(0, 4))`: a place under 0 counts from the end)
    purrTaken: [
        "List<T> purrTaken<T>(mut List<T> of, int at, int some)",
        "{",
        "    int from = at < 0 ? Math.Max(of.count + at, 0) : Math.Min(at, of.count);",
        "    mut List<T> taken = [];",
        "    for (mut int left = Math.Min(some, of.count - from); left > 0; left--) { taken.Add(of[from]); of.RemoveAt(from); }",
        "    return taken;",
        "}",
    ],
    // (`for (const p of this.ps.filter(...)) this.ps.splice(this.ps.indexOf(p), 1);`: where the others it picked are, once the one at `gone` is taken out)
    purrShut: ["void purrShut(mut List<int> places, int gone) { for (mut int i = 0; i < places.count; i++) if (places[i] > gone) places[i]--; }"],
    purrTakenOf: ["List<T> purrTakenOf<T>(List<T> all, int at, int some) { mut List<T> of = all; return purrTaken<T>(of, at, some); }"],
    purrTakenFor: [
        "List<T> purrTakenFor<T>(mut List<T> of, int at, int some, List<T> more)",
        "{",
        "    int from = at < 0 ? Math.Max(of.count + at, 0) : Math.Min(at, of.count);",
        "    List<T> taken = purrTaken<T>(of, from, some);",
        "    for (mut int i = 0; i < more.count; i++) of.Insert(from + i, more[i]);",
        "    return taken;",
        "}",
    ],
    // (this.hp-- of another entity: what it was)
    purrWas: ["T purrWas<T>(T was, T now) { return was; }"],
};

/** The function that sets a field of another entity's component, and gives what it set. */
export function setsField(name: string, component: string, field: string, type: string): string[] {
    return [
        `${type} ${name}(mut World world, Entity<${component}> on, ${type} value)`,
        "{",
        `    world.Edit<${component}>(on, its) { its.${field} = value; }`,
        "    return value;",
        "}",
    ];
}

/** ...a field of this entity's own component, or of a plain class's object in one of its methods. */
export function setsOwnField(name: string, of: string, field: string, type: string): string[] {
    return [`${type} ${name}(mut ${of} its, ${type} value) { its.${field} = value; return value; }`];
}
