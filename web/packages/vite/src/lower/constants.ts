// What a field starts as, where that is known before the match: the constant that TypeScript's initializer is, in Purr.
// What isn't one is worked out as each object is made (making.ts), or refused where nothing could.

import ts from "@typescript/typescript6";
import type { Classes } from "./classes.js";
import { floatText, intText, madeOf, maker, maySkip, purrText, textOf, typedZero, zeroOf } from "./code.js";
import { LINK_PART, linkInfo } from "./links.js";
import { namesNone, nothing } from "./maybe.js";
import { OWN_ENUMS, ownEnumNames, problemAt, purrWord, sameType, type Problem, type PType, type SimPlain } from "./model.js";

export class Constants {
    constructor(private readonly checker: ts.TypeChecker, private readonly classes: Classes, private readonly problems: Problem[]) {}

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

    /** A field's initializer, as Purr's default: a constant. null for the type's zero. */
    constant(node: ts.Expression, type: PType): string | null {
        const resolveConst = (e: ts.Expression): ts.Expression | null => {
            if (!ts.isIdentifier(e)) return null;
            const sym = this.checker.getSymbolAtLocation(e);
            const target = sym && (sym.flags & ts.SymbolFlags.Alias) ? this.checker.getAliasedSymbol(sym) : sym;
            const declared = target?.valueDeclaration ?? target?.declarations?.[0];
            if (declared && ts.isVariableDeclaration(declared) && declared.initializer
                && (ts.getCombinedNodeFlags(declared) & ts.NodeFlags.Const) !== 0) return declared.initializer;
            return null;
        };
        const number = (e: ts.Expression): number | null => {
            if (ts.isNumericLiteral(e)) return Number(e.text.replace(/_/g, ""));
            const init = resolveConst(e);
            if (init) return number(init);
            if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.MinusToken) {
                const n = number(e.operand);
                return n === null ? null : -n;
            }
            if (ts.isPrefixUnaryExpression(e) && e.operator === ts.SyntaxKind.TildeToken) {
                const n = number(e.operand);
                return n !== null && Number.isInteger(n) ? ~n : null;
            }
            if (ts.isParenthesizedExpression(e) || ts.isAsExpression(e)) return number(e.expression);
            const member = this.classes.enumNumber(e); // An enum's value is its number
            if (member !== undefined) return member;
            if (ts.isBinaryExpression(e)) {
                const l = number(e.left);
                const r = number(e.right);
                if (l === null || r === null) return null;
                switch (e.operatorToken.kind) {
                case ts.SyntaxKind.PlusToken: return l + r;
                case ts.SyntaxKind.MinusToken: return l - r;
                case ts.SyntaxKind.AsteriskToken: return l * r;
                case ts.SyntaxKind.LessThanLessThanToken: return Number.isInteger(l) && Number.isInteger(r) ? (l << r) : null;
                case ts.SyntaxKind.GreaterThanGreaterThanToken: return Number.isInteger(l) && Number.isInteger(r) ? (l >> r) : null;
                case ts.SyntaxKind.GreaterThanGreaterThanGreaterThanToken: return Number.isInteger(l) && Number.isInteger(r) ? (l >>> r) : null;
                case ts.SyntaxKind.BarToken: return Number.isInteger(l) && Number.isInteger(r) ? (l | r) : null;
                case ts.SyntaxKind.AmpersandToken: return Number.isInteger(l) && Number.isInteger(r) ? (l & r) : null;
                case ts.SyntaxKind.CaretToken: return Number.isInteger(l) && Number.isInteger(r) ? (l ^ r) : null;
                }
            }
            return null;
        };
        if (type.k === "maybe") { // It starts at none, or at what's written
            if (nothing(node)) return null;
            const before = this.problems.length, constant = this.constant(node, type.of) ?? typedZero(type.of);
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
        switch (type.k) {
        case "enum": {
            let expr = resolveConst(node) ?? node;
            while (ts.isParenthesizedExpression(expr) || ts.isAsExpression(expr)) expr = expr.expression;
            const member = this.classes.enumMember(expr);
            if (member && sameType(member.type, type)) return member.code;
            return refuse(`a constant member of ${type.of.name.text}`);
        }
        case "float": case "int": {
            const n = number(node);
            if (n === null) return refuse("a constant number");
            if (type.k === "int" && !Number.isInteger(n)) {
                this.problems.push(problemAt("PTS0005", node, `This field is an i32, and ${node.getText()} is a fraction`));
                return null;
            }
            if (type.k === "int" && (n < -2147483648 || n > 2147483647)) {
                this.problems.push(problemAt("PTS0005", node, "An i32 field needs a whole number from -2147483648 to 2147483647"));
                return null;
            }
            if (!Number.isFinite(Math.fround(n))) return refuse("a number that fits in an f32");
            if (n === 0) return null;
            return type.k === "int" ? intText(n) : floatText(n);
        }
        case "bool": {
            const expr = resolveConst(node) ?? node;
            if (expr.kind === ts.SyntaxKind.TrueKeyword) return "true";
            if (expr.kind === ts.SyntaxKind.FalseKeyword) return null;
            return refuse("true or false");
        }
        case "text": {
            // Written there, or a constant (local or imported: const CALLED = "bumper")
            const written: ts.Expression = resolveConst(node) ?? node;
            const text = textOf(written);
            if (text === null) return refuse("a constant string");
            if (text === "") return null;
            return purrText(text) ?? refuse("text with no control characters");
        }
        case "list": {
            if (!ts.isArrayLiteralExpression(node)) return refuse("a constant list");
            const items: string[] = [];
            for (const element of node.elements) {
                const before = this.problems.length;
                const item = ts.isSpreadElement(element) ? lacks("A spread isn't one.")
                    : this.constant(element, type.of);
                if (this.problems.length !== before) return null;
                items.push(item ?? zeroOf(type.of));
            }
            return items.length ? `[${items.join(", ")}]` : null;
        }
        case "map": {
            if (ts.isNewExpression(node) && ts.isIdentifier(node.expression) && node.expression.text === "Map") {
                if (!node.arguments || node.arguments.length === 0) return null;
                return refuse("an empty Map");
            }
            return refuse("an empty Map");
        }
        case "set": {
            if (ts.isNewExpression(node) && ts.isIdentifier(node.expression) && node.expression.text === "Set") {
                if (!node.arguments || node.arguments.length === 0) return null;
                if (node.arguments.length === 1 && ts.isArrayLiteralExpression(node.arguments[0]!)) {
                    const items: string[] = [];
                    for (const element of node.arguments[0]!.elements) {
                        const before = this.problems.length;
                        const item = ts.isSpreadElement(element) ? lacks("A spread isn't one.")
                            : this.constant(element, type.of);
                        if (this.problems.length !== before) return null;
                        items.push(item ?? zeroOf(type.of));
                    }
                    return items.length ? `[${items.join(", ")}]` : null;
                }
                return refuse("a constant Set");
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
            const text = node.getText().replace(/\s+/g, "");
            const known: Record<string, string | null> = {
                "Vec2.zero": null, "Vec3.zero": null, "Vec2.one": "float2(1, 1)", "Vec3.one": "float3(1, 1, 1)",
                "Vec3.up": "float3(0, 1, 0)", "Vec3.down": "float3(0, -1, 0)", "Vec3.right": "float3(1, 0, 0)",
                "Vec3.left": "float3(-1, 0, 0)", "Vec3.forward": "float3(0, 0, 1)", "Vec3.back": "float3(0, 0, -1)",
                "Quat.identity": "quaternion.identity",
            };
            if (text in known) return known[text]!;
            if (ts.isNewExpression(node) && ts.isIdentifier(node.expression)) {
                const parts = (node.arguments ?? []).map(number);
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
            let literal: ts.Expression = node;
            while (ts.isParenthesizedExpression(literal) || ts.isAsExpression(literal) || ts.isSatisfiesExpression(literal)) literal = literal.expression;
            const struct = type.of;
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
            const given = new Map<string, ts.Expression>();
            for (const property of literal.properties) {
                const name = property.name && (ts.isIdentifier(property.name) || ts.isStringLiteral(property.name)) ? property.name.text : null;
                if (!name || !ts.isPropertyAssignment(property)) return refuse(`a constant ${struct.said}, like { ${struct.fields[0]?.name ?? "x"}: ... }`);
                if (!struct.fields.some(f => f.name === name)) {
                    return lacks(`${struct.said} has no field ${name}.`);
                }
                given.set(name, property.initializer);
            }
            const parts: string[] = [];
            for (const field of struct.fields) {
                const value = given.get(field.name);
                if (!value && maySkip(field.node)) continue;
                if (!value) return lacks(`${struct.said}'s ${field.name} is missing.`);
                const before = this.problems.length;
                const constant = this.constant(value, field.type);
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
