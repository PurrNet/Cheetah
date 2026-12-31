// Which fields of a simulated class are this machine's by their type alone, as `@local` ones are: those of an object that a
// package or the browser makes (`sprite: Phaser.GameObjects.Sprite`, `mesh = new THREE.Mesh()`, `sounds: Howl[]`). Only what
// is certain: a number, a text or a type of the game's own never is, whatever package names it, and what may be either is
// refused as it was.

import ts from "@typescript/typescript6";

/**
 * A package's vectors, turns, colours and shapes: values that the match has its own of (`Vec3`, `Quat`), so a field of one is
 * more likely the match's than the page's. Some engines have an object of the scene with such a name too, a
 * `Phaser.GameObjects.Rectangle`, which holds more than numbers.
 */
const VALUES: ReadonlySet<string> = new Set([
    "Vector2", "Vector3", "Vector4", "Vec2", "Vec3", "Vec4", "Point", "ObservablePoint", "DOMPoint", "DOMPointReadOnly",
    "Quaternion", "Quat", "Euler", "Matrix", "Matrix2", "Matrix2D", "Matrix3", "Matrix4", "Mat3", "Mat4", "TransformMatrix", "DOMMatrix", "DOMMatrixReadOnly",
    "Color", "Color3", "Color4", "Spherical", "Cylindrical", "Box2", "Box3", "Sphere", "Plane", "Ray", "Line", "Line3", "Triangle",
    "Rectangle", "RoundedRectangle", "Circle", "Ellipse", "Polygon", "DOMRect", "DOMRectReadOnly",
]);

/** A package's physics, which the match has its own of as well: what one moves would be of this machine alone. */
const BODIES: ReadonlySet<string> = new Set(["Body", "StaticBody", "BodyType", "PhysicsBody", "PhysicsAggregate", "PhysicsImpostor"]);
const PHYSICS = /[\\/](cannon(-es)?|matter-js|planck(-js)?|p2(-es)?|ammo\.?js|ammojs-typed|oimo|box2d[\w-]*|jolt-physics|havok|rapier[\w-]*)[\\/]/;

const IN_PACKAGE = /[\\/]node_modules[\\/]/;
const FLAT = /[\\/](phaser|matter-js|planck(-js)?|p2(-es)?|box2d[\w-]*|rapier2d[\w-]*)[\\/]/;

/** The name that a package has `type` by: `BodyType` of `type BodyType = { ... }` too. */
function nameOf({ aliasSymbol: alias, symbol }: ts.Type): string {
    return (alias?.declarations?.every(d => IN_PACKAGE.test(d.getSourceFile().fileName)) ? alias : symbol)?.name ?? "";
}

/** The match's own body where `type` is a package's: `Phaser.Physics.Arcade.Body`, `CANNON.Body`. */
export function bodyOf(type: ts.Type): string | null {
    const file = type.symbol?.declarations?.[0]?.getSourceFile().fileName ?? "", name = nameOf(type);
    if (!IN_PACKAGE.test(file) || !BODIES.has(name) && !(PHYSICS.test(file) && /^(Rigid|b2)?Body(Type)?$/.test(name))) return null;
    return FLAT.test(file) ? "Physics2D.Body" : "Physics3D.Body";
}

/** What a type is, of whose a field of it would be. */
type Whose = "page" | "nothing" | "other";

/** Whether every one of `all` is the page's, but for null and undefined. */
const every = (all: readonly Whose[]): Whose => all.includes("other") ? "other" : all.includes("page") ? "page" : "nothing";

export class PageTypes {
    /** `own`: whether a declaration is in the game's own files; `match`: whether a type is one that the match keeps. */
    constructor(private readonly checker: ts.TypeChecker, private readonly own: (declared: ts.Node) => boolean, private readonly match: (type: ts.Type) => boolean) {}

    /** Whether a field of `type` is this machine's: it can hold nothing but the page's objects. */
    has(type: ts.Type): boolean {
        return this.whose(type) === "page";
    }

    /** What a field of `type` holds, or each of a list of them. */
    holds(type: ts.Type): Holds {
        const each = this.checker.getNonNullableType(type), first = each.isUnion() ? each.types[0]! : each, args = () => this.checker.getTypeArguments(first as ts.TypeReference);
        const of = this.checker.isArrayType(first) || /^(Readonly|Weak)?(Map|Set)$/.test(first.symbol?.name ?? "") ? args().at(-1) ?? first : first;
        const has = (name: string) => !!this.checker.getPropertyOfType(of, name), name = of.symbol?.name ?? "";
        const kind = (has("position") && has("parent") || has("setPosition") && has("parentContainer")) && !/(Camera|Light)$/.test(name) || /Scene$/.test(name) ? "scene"
            : /^(Key|CursorKeys|Pointer|Gamepad|(Keyboard|Mouse|Touch|Gamepad)(Plugin|Manager)|(Keyboard|Mouse|Pointer|Touch)Event)$/.test(type.aliasSymbol?.name ?? name) ? "device" : "other";
        return { kind, own: !/Scene$/.test(name) && of.symbol?.declarations?.some(d => ts.isClassDeclaration(d) && this.own(d)) ? name : null };
    }

    private whose(type: ts.Type, within: readonly ts.Type[] = []): Whose {
        if (type.flags & (ts.TypeFlags.Null | ts.TypeFlags.Undefined)) return "nothing";
        if (within.includes(type) || within.length > 8) return "other";
        const inside = [...within, type], of = (t: ts.Type) => this.whose(t, inside);
        if (type.isUnion()) return every(type.types.map(of));
        if (type.isIntersection()) { // A sprite that has a body, as a package has it. What the game's own files add may be the match's
            const all = type.types.map(of);
            return all.includes("page") && type.types.every((t, i) => all[i] === "page" || !!t.symbol?.declarations?.length && !t.symbol.declarations.some(this.own)) ? "page" : "other";
        }
        if (!(type.flags & ts.TypeFlags.Object) || this.match(type)) return "other";
        const args = () => this.checker.getTypeArguments(type as ts.TypeReference);
        if (this.checker.isArrayType(type) || this.checker.isTupleType(type)) return args().length && every(args().map(of)) === "page" ? "page" : "other";
        const declared = type.symbol?.declarations ?? [], [first] = declared, name = nameOf(type);
        if (!first) return "other";
        if (declared.every(inJavaScript)) {
            if (/^(Readonly|Weak)?(Map|Set)$/.test(name)) return args().some(t => of(t) === "page") ? "page" : "other"; // (Which key a mesh has is the page's too)
            const each = this.checker.getIndexTypeOfType(type, ts.IndexKind.String); // Record<string, Mesh>
            return each && !this.checker.getPropertiesOfType(type).length ? of(each) === "page" ? "page" : "other" : "other";
        }
        if (declared.some(this.own)) {
            const above = ts.isClassDeclaration(first) ? this.checker.getBaseTypes(type as ts.InterfaceType) : [];
            return above.length ? every(above.map(of)) : "other"; // class Bullet extends Phaser.Physics.Arcade.Sprite
        }
        if (type.getCallSignatures().length && !type.getProperties().length) return "other";
        if (BODIES.has(name) || declared.some(d => PHYSICS.test(d.getSourceFile().fileName))) return "other";
        return (VALUES.has(name) || !this.does(type)) && this.isData(type) ? "other" : "page";
    }

    /** Whether something of `type`'s is a method. */
    private does(type: ts.Type): boolean {
        return this.checker.getPropertiesOfType(type).some(p => !!(p.flags & ts.SymbolFlags.Method));
    }

    /** Whether all that `type` holds is numbers, texts and such, as a vector's and a plain object's are. */
    private isData(type: ts.Type, within: readonly ts.Type[] = []): boolean {
        if (within.includes(type)) return true;
        const inside = [...within, type], of = (t: ts.Type) => this.isData(t, inside);
        if (type.isUnionOrIntersection()) return type.types.every(of);
        if (!(type.flags & ts.TypeFlags.Object)) return !(type.flags & (ts.TypeFlags.Any | ts.TypeFlags.Unknown));
        if (this.checker.isArrayType(type) || this.checker.isTupleType(type)) return this.checker.getTypeArguments(type as ts.TypeReference).every(of);
        if (type.symbol?.declarations?.every(inJavaScript)) return /Array$/.test(type.symbol.name);
        const has = this.checker.getPropertiesOfType(type).filter(p => !(p.flags & ts.SymbolFlags.Method)
            && !(ts.getCombinedModifierFlags(p.valueDeclaration as ts.Declaration ?? type.symbol.valueDeclaration!) & (ts.ModifierFlags.Private | ts.ModifierFlags.Protected | ts.ModifierFlags.Static)));
        const kinds = has.map(p => this.checker.getTypeOfSymbol(p)).filter(t => !t.getCallSignatures().length);
        return kinds.length > 0 && kinds.every(of);
    }
}

/** What this machine's field holds. */
export interface Holds {
    /** What a scene has or the scene itself, a player's key or pointer, or anything else. */
    readonly kind: "scene" | "device" | "other";
    /** The game's own class that it's one of, `Player` where that extends a sprite: the match knows it once it is simulated. */
    readonly own: string | null;
}

/** Where the page makes what a field of an object of the class `cls` holds: a model where the scene is, and anything else as the object is shown. */
export function madeIn({ kind }: Holds, cls: string): string {
    return kind === "scene" ? `sim.models(${cls}, ...)` : "an @on(Events.Shown) @local method";
}

/** What to do where the match is to have or to use what `holds` says: `otherwise`, but for an object of the game's own. */
export function instead({ own }: Holds, otherwise: string): string {
    return own ? `Make ${own} extend Simulated.` : otherwise;
}

/** What is wrong with the use of this machine's field `name` in `by`, simulated code. */
export function notInMatch(by: string, name: string, holds: Holds): string {
    return `${by} can't use ${name}, it's this machine's. ${instead(holds, holds.kind === "device" ? "Send it in the player's Input." : "Use it in a @view.")}`;
}

/** Whether `declared` is JavaScript's own, as `Map` and `Date` are, and not the browser's. */
function inJavaScript(declared: ts.Node): boolean {
    const file = declared.getSourceFile().fileName;
    return /[\\/]lib\.[\w.]*d\.ts$/.test(file) && !/[\\/]lib\.(dom|webworker)[\w.]*$/.test(file);
}
