// What a field starts as, where that is known before the match: the constant that TypeScript's initializer is, in Purr.
// What isn't one is worked out as each object is made (making.ts), or refused where nothing could.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import { bare } from "./changes.js";
import { floatText, intText, madeOf, maker, maySkip, purrText, typedZero, zeroOf } from "./code.js";
import { pairsIn } from "./filled.js";
import { LINK_PART, linkInfo } from "./links.js";
import { namesNone, nothing } from "./maybe.js";
import { OWN_ENUMS, ownEnumNames, problemAt, purrWord, sameType, type Problem, type PType, type SimPlain } from "./model.js";

export class Constants {
    /** `matchs`: what it gives is the match's, and not only tried. */
    constructor(private readonly classes: Classes, private readonly problems: Problem[], private readonly matchs = false) {}

    /** Where code gives the field that starts at `node` a value it works out. */
    private elsewhere(node: ts.Node): string {
        let field = node;
        while (field.parent && !ts.isPropertyDeclaration(field)) field = field.parent;
        if (!ts.isPropertyDeclaration(field)) return "Write its value here.";
        const name = field.name.getText(), kind = this.classes.byNode.get(field.parent as ts.ClassDeclaration)?.kind;
        if (kind === "event") return `Set ${name} where the event is sent.`;
        if (kind === "input") return `Set ${name} in sample(...).`;
        return ts.getCombinedModifierFlags(field) & ts.ModifierFlags.Static ? `Set ${name} in a static @on(Events.Started) method.` : `Set ${name} in the constructor.`;
    }

    /** What the fields of an object of `plain` start as, those of the classes above it first, up to `last` where it's given. */
    startsOf(plain: SimPlain, last: SimPlain = plain): Map<string, ts.Expression> {
        const starts = new Map<string, ts.Expression>();
        const add = (at: SimPlain | null): void => {
            if (!at) return;
            add(at.above);
            for (const [name, start] of at.starts) starts.set(name, start);
        };
        add(last);
        return starts;
    }

    /**
     * An object of a plain class with its fields as `set` has them: Purr's literal of the ones that aren't zero, and which
     * class it is where that is one of a family. null where all are zero, or after saying which can't be.
     */
    started(plain: SimPlain, set: ReadonlyMap<string, ts.Expression>): string | null {
        const { struct } = plain, { family } = struct;
        const parts: string[] = family ? [`${family.tag} = ${family.kinds.indexOf(plain) + 1}`] : [];
        for (const field of struct.fields) {
            const start = plain.has.has(field.name) ? set.get(field.name) : undefined;
            const value = start ? this.constant(start, field.type) : null;
            if (value !== null) parts.push(`${purrWord(field.name)} = ${value}`);
        }
        return parts.length ? `${struct.name} { ${parts.join(", ")} }` : null;
    }

    /** `brain = new Machine(3)`: what its constructor sets, which for a field's start is a constant for each. null after saying why not. */
    private made(node: ts.NewExpression, plain: SimPlain, lacks: (why: string) => null): Map<string, ts.Expression> | null {
        const by = maker(plain), { name } = plain.cls, given = node.arguments ?? [], takes = by?.maker!.params.length ?? 0;
        if (given.length > takes) return lacks(`${name} takes ${takes} value${takes === 1 ? "" : "s"}.`);
        const set = new Map<string, ts.Expression>();
        const run = (at: SimPlain | null, given: readonly ts.Expression[]): boolean => {
            if (!at) return true;
            const args = new Map<string, ts.Expression | null>(); // (null: one it may be without, which is none)
            const start = (field: string, from: ts.Expression | null) => { if (from) set.set(field, from); else set.delete(field); };
            const own = () => {
                for (const [field, from] of at.starts) set.set(field, from);
                for (const field of at.kept) start(field, args.get(field)!);
            };
            if (!at.maker) {
                if (!run(at.above, given)) return false;
                own();
                return true;
            }
            const no = (why: string) => { lacks(why); return false; };
            for (const [i, p] of at.maker.params.entries()) {
                const from = given[i] && !(p.start && nothing(given[i]) === "undefined") ? given[i] : p.node.initializer;
                if (!from && !p.loose) return no(`new ${name}(...) is missing ${p.name}.`);
                args.set(p.name, from ?? null);
            }
            const from = (e: ts.Expression) => ts.isIdentifier(e) && args.has(e.text) ? args.get(e.text)! : e;
            if (!at.above) own();
            for (const line of at.maker.node.body!.statements) {
                const e = ts.isExpressionStatement(line) ? line.expression : undefined;
                if (e && ts.isCallExpression(e) && e.expression.kind === ts.SyntaxKind.SuperKeyword) {
                    const passed = e.arguments.map(from);
                    while (passed.length && !passed.at(-1)) passed.pop();
                    if (passed.some(e => !e)) return no(`super(...) in ${at.cls.name} is missing a value.`);
                    if (!run(at.above, passed as ts.Expression[])) return false;
                    own();
                    continue;
                }
                const to = e && ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken && ts.isPropertyAccessExpression(e.left)
                    && e.left.expression.kind === ts.SyntaxKind.ThisKeyword ? e.left.name.text : undefined;
                if (!to) return no(`${at.cls.name}'s constructor does more than set its fields.`);
                start(to, from((e as ts.BinaryExpression).right));
            }
            return true;
        };
        return run(plain, given) ? set : null;
    }

    /**
     * A field's initializer, as Purr's default: a constant. null for the type's zero. `names`: whether a list or an object may
     * be one that is a constant outside, by its name. A field that starts at one has that one itself, which its class's constructor gives it.
     */
    constant(node: ts.Expression, type: PType, names = false): string | null {
        const { outside } = this.classes, number = (e: ts.Expression): number | null => {
            const value = outside.value(e);
            return typeof value === "number" ? value : null;
        };
        if (this.matchs) outside.use(node);
        // (What never changes is the same by any name. A list or an object is one, which another name shares)
        const named = outside.follow(node), at = names ? named : bare(node), sharesOne = (e: ts.Expression) => !names && at !== e && !!outside.literal(e);
        if (type.k === "maybe") { // It starts at none, or at what's written
            if (nothing(node)) return null;
            const before = this.problems.length, constant = this.constant(node, type.of, names) ?? typedZero(type.of);
            if (constant === null && this.problems.length === before) {
                this.problems.push(problemAt("PTS0002", node, `A field that can be ${type.none === "undefined" ? "undefined" : "null"} must start at ${type.none === "undefined" ? "undefined" : "null"}. ${this.elsewhere(node)}`));
            }
            return constant;
        }
        if (namesNone(type) && nothing(node) === "undefined") return null;
        const said = (message: string) => {
            this.problems.push(problemAt("PTS0002", node, message));
            return null;
        };
        const refuse = (expected: string) => said(`Expected ${expected}. ${this.elsewhere(node)}`), lacks = (why: string) => said(`Expected a constant. ${why}`);
        const listed = (list: ts.ArrayLiteralExpression, of: PType): string | null => {
            const items: string[] = [], elements = outside.items(list);
            if (!elements || elements.some(e => e.parent !== list && sharesOne(e))) return refuse("a constant list");
            for (const element of elements) {
                const before = this.problems.length, item = this.constant(element, of, names);
                if (this.problems.length !== before) return null;
                items.push(item ?? zeroOf(of));
            }
            return items.length ? `[${items.join(", ")}]` : null;
        };
        const entries = (list: ts.ArrayLiteralExpression, key: PType, value: PType): string | null => {
            const items = outside.items(list), pairs = items && pairsIn(items, e => outside.literal(e)), written: string[] = [];
            if (!pairs || pairs.some(([, v]) => sharesOne(v))) return refuse("constant pairs, like [[\"a\", 1]]");
            for (const pair of pairs) {
                const before = this.problems.length, [k, v] = [key, value].map((of, i) => this.constant(pair[i]!, of, names) ?? zeroOf(of));
                if (this.problems.length !== before) return null;
                written.push(`${k}: ${v}`);
            }
            return written.length ? `[${written.join(", ")}]` : null;
        };
        switch (type.k) {
        case "enum": {
            const member = this.classes.enumMember(named);
            if (member && sameType(member.type, type)) return member.code;
            return refuse(`a constant member of ${type.of.name.text}`);
        }
        case "float": case "int": {
            const n = number(node);
            if (n === null) return refuse("a constant number");
            if (type.k === "int" && Math.abs(n) === Infinity) {
                this.problems.push(problemAt("PTS0002", node, `An i32 has no Infinity. Use ${n > 0 ? "2147483647" : "-2147483648"}.`));
                return null;
            }
            if (type.k === "int" && !Number.isInteger(n)) {
                this.problems.push(problemAt("PTS0005", node, `This field is an i32, and ${node.getText()} is a fraction`));
                return null;
            }
            if (type.k === "int" && (n < -2147483648 || n > 2147483647)) {
                this.problems.push(problemAt("PTS0005", node, "An i32 field needs a whole number from -2147483648 to 2147483647"));
                return null;
            }
            if (Number.isFinite(n) && !Number.isFinite(Math.fround(n))) return refuse("a number that fits in an f32");
            if (n === 0) return type.k === "float" && Object.is(n, -0) ? "-0.0" : null;
            return type.k === "int" ? intText(n) : floatText(n);
        }
        case "bool": {
            const value = outside.value(node);
            return typeof value !== "boolean" ? refuse("true or false") : value ? "true" : null;
        }
        case "text": {
            const text = outside.value(node); // Written there, or a constant (local or imported: const CALLED = "bumper")
            if (typeof text !== "string") return refuse("a constant string");
            if (text === "") return null;
            return purrText(text) ?? refuse("text with no control characters");
        }
        case "list": {
            return ts.isArrayLiteralExpression(at) ? listed(at, type.of) : refuse("a constant list");
        }
        case "map": {
            if (ts.isNewExpression(at) && ts.isIdentifier(at.expression) && at.expression.text === "Map") {
                if (!at.arguments || at.arguments.length === 0) return null;
                const of = outside.literal(at.arguments[0]!);
                if (at.arguments.length === 1 && of && ts.isArrayLiteralExpression(of)) return entries(of, type.key, type.value);
            }
            return refuse("constant pairs, like new Map([[\"a\", 1]])");
        }
        case "set": {
            if (ts.isNewExpression(at) && ts.isIdentifier(at.expression) && at.expression.text === "Set") {
                if (!at.arguments || at.arguments.length === 0) return null;
                const of = outside.literal(at.arguments[0]!);
                if (at.arguments.length === 1 && of && ts.isArrayLiteralExpression(of)) return listed(of, type.of);
            }
            return refuse("a constant Set");
        }
        case "entity":
            if (node.kind === ts.SyntaxKind.NullKeyword) return null;
            return refuse("null");
        case "player":
            if (ts.isIdentifier(node) && node.text === "noPlayer") return null;
            return refuse("noPlayer");
        case "vec2": case "vec3": case "quat": {
            const text = named.getText().replace(/\s+/g, "");
            const known: Record<string, string | null> = {
                "Vec2.zero": null, "Vec3.zero": null, "Vec2.one": "float2(1, 1)", "Vec3.one": "float3(1, 1, 1)",
                "Vec3.up": "float3(0, 1, 0)", "Vec3.down": "float3(0, -1, 0)", "Vec3.right": "float3(1, 0, 0)",
                "Vec3.left": "float3(-1, 0, 0)", "Vec3.forward": "float3(0, 0, 1)", "Vec3.back": "float3(0, 0, -1)",
                "Quat.identity": "quaternion.identity",
            };
            if (text in known) return known[text]!;
            if (ts.isNewExpression(named) && ts.isIdentifier(named.expression)) {
                const parts = (named.arguments ?? []).map(number);
                const size = type.k === "vec2" ? 2 : type.k === "vec3" ? 3 : 4;
                if (parts.every(p => p !== null) && parts.length <= size) {
                    const values = parts as number[];
                    while (values.length < size) values.push(type.k === "quat" && values.length === 3 ? 1 : 0);
                    if (type.k !== "quat" && values.every(v => v === 0)) return null;
                    return `${type.k === "quat" ? "quaternion" : `float${size}`}(${values.map(v => floatText(v)).join(", ")})`;
                }
            }
            return refuse(`a constant ${type.k === "vec2" ? "Vec2" : type.k === "vec3" ? "Vec3" : "Quat"}`);
        }
        case "struct": {
            // `{ x: 1, y: 2 }`: every field a constant, and Purr's struct literal of those that aren't the field's zero
            const literal = at, struct = type.of;
            if (struct.plain) {
                if (struct.broken) return null;
                if (struct.family && literal.kind === ts.SyntaxKind.NullKeyword) return null;
                const plain = ts.isNewExpression(literal) ? this.classes.plainMade(literal) : undefined;
                if (plain?.struct !== struct || struct.family && !struct.family.kinds.includes(plain)) {
                    return refuse(struct.family ? `null or a new ${madeOf(struct)}(...)` : `new ${struct.name}(...)`);
                }
                const set = this.made(literal as ts.NewExpression, plain, lacks);
                return set && this.started(plain, set);
            }
            if (!ts.isObjectLiteralExpression(literal)) return refuse(`a constant ${struct.said}, like { ${struct.fields[0]?.name ?? "x"}: ... }`);
            if (struct.broken) return null;
            const given = outside.fields(literal);
            if (!given || [...given.values()].some(e => (e.parent.parent !== literal || ts.isShorthandPropertyAssignment(e.parent)) && sharesOne(e))) {
                return refuse(`a constant ${struct.said}, like { ${struct.fields[0]?.name ?? "x"}: ... }`);
            }
            for (const name of given.keys()) if (!struct.fields.some(f => f.name === name)) return lacks(`${struct.said} has no field ${name}.`);
            const parts: string[] = [];
            for (const field of struct.fields) {
                const value = given.get(field.name);
                if (!value && maySkip(field.node)) continue;
                if (!value) return lacks(`${struct.said}'s ${field.name} is missing.`);
                const before = this.problems.length;
                const constant = this.constant(value, field.type, names);
                if (this.problems.length !== before) return null;
                if (constant !== null) parts.push(`${purrWord(field.name)} = ${constant}`);
            }
            return parts.length ? `${struct.name} { ${parts.join(", ")} }` : null;
        }
        case "shared":
            if (ts.isNewExpression(node) && node.expression.getText() === type.name && !node.arguments?.length) return null;
            if (ts.isPropertyAccessExpression(node) && this.classes.shared.enums.has(type.name)
                && node.expression.getText() === type.name) return node.getText();
            return refuse("a shared enum member or new " + type.name + "()");
        case "geoMesh":
            if (ts.isNewExpression(node) && node.getText().replace(/\s+/g, "") === "newGeometry.Mesh()") return null;
            return refuse("new Geometry.Mesh()");
        case "geoBounds":
            if (ts.isNewExpression(node) && node.getText().replace(/\s+/g, "") === "newGeometry.Bounds()") return null;
            return refuse("new Geometry.Bounds()");
        case "navMesh":
            if (ts.isNewExpression(node) && node.getText().replace(/\s+/g, "") === "newNavigation.NavMesh()") return null;
            return refuse("new Navigation.NavMesh()");
        case "audience": {
            const text = node.getText().replace(/\s+/g, "");
            if (text === "Audience.none") return null;
            if (text === "Audience.all") return "Audience.All";
            return refuse("Audience.none or Audience.all");
        }
        case "visibilityGroup": {
            const text = node.getText().replace(/\s+/g, "");
            if (text === "VisibilityGroup.none") return null;
            return refuse("VisibilityGroup.none");
        }
        case "linkSettings": {
            const given = new Map<string, ts.Expression>();
            if (!this.classes.constantOptions(node, given)) return refuse("a link's settings with constant values, like { endPoint: new Vec3(0, 0, 3) }");
            const fields: string[] = [];
            let area = 0, cost: string | undefined;
            for (const [name, expr] of given) {
                if (!LINK_PART.options.includes(name)) return lacks(`A link's settings have no ${name}.`);
                const { type: of, field, opposite } = LINK_PART.members[name]!, before = this.problems.length;
                const constant = this.constant(expr, of);
                if (this.problems.length !== before) return null;
                if (field) fields.push(`${field.replace("info.", "")} = ${opposite ? constant === null ? "true" : "false" : constant ?? zeroOf(of)}`);
                else if (name === "area") area = Number(constant ?? 0);
                else if (!constant?.startsWith("-")) cost = constant ?? "0.0";
            }
            if (area < 0 || area > 31) return refuse("an area from 0 to 31");
            return linkInfo(fields, area, cost);
        }
        case "navPathStatus": case "navAvoidance": case "navObstacleShape": case "behaviorStatus": {
            const own = OWN_ENUMS[type.k], [on, name = ""] = node.getText().replace(/\s+/g, "").replace(/^Navigation\./, "").split(".");
            if (on !== own.said || !Object.hasOwn(own.names, name)) return refuse(`${own.said}.${ownEnumNames(own)}`);
            return name === Object.keys(own.names)[0] ? null : `${own.purr}.${own.names[name]}`;
        }
        default:
            return refuse("a constant");
        }
    }

    /** The starts of a plain class's own fields as lines that set them, one without any too (`left?: i32`) where JavaScript sets it. */
    startLines(plain: SimPlain): { code: string; at: ts.Node }[] {
        return plain.cls.node.members.flatMap(member => {
            if (!ts.isPropertyDeclaration(member) || ts.getCombinedModifierFlags(member) & (ts.ModifierFlags.Static | ts.ModifierFlags.Abstract | ts.ModifierFlags.Ambient)) return [];
            const name = member.name.getText(), start = plain.starts.get(name), field = plain.has.has(name) ? plain.struct.fields.find(f => f.name === name) : undefined;
            if (!field || !start && !this.classes.defines) return [];
            return [{ code: `purrMe.${purrWord(name)} = ${start && this.constant(start, field.type) || zeroOf(field.type)};`, at: start ?? member }];
        });
    }
}
