// Physics3D.WheelCollider in simulated TypeScript, on the Box3D package's Wheel: what each of its
// members is of the Wheel, held to what Unity holds it to, and the parts of a wheel that are values of their own.
//
// A wheel is a part of its car: an entity of its own (Box3D.Part, Box3D.Wheel), which the car's `PurrWheel_<name>`
// component keeps. So a wheel in the code is a reference, `Entity<Box3D.Wheel>`, read through the World and changed in
// an Edit (code.ts), wherever it comes from: a method's parameter, `car.frontLeft`, a variable, a list, a helper's.

import ts from "@typescript/typescript6";
import { BOOL, FLOAT, INT, QUAT, VEC3, type PType, type SimEntity, type SimEntitySlot, type SimStruct } from "./model.js";

export const WHEEL_COMPONENT = "Box3D.Wheel";

/** One of a defined entity's physics components. */
export type PhysicsSlot = Extract<SimEntitySlot, { kind: "physics" }>;

export type WheelSlot = PhysicsSlot & { readonly tsName: "WheelCollider" };

export function isWheel(slot: SimEntitySlot): slot is WheelSlot {
    return slot.kind === "physics" && slot.tsName === "WheelCollider";
}

/** The wheels of a defined entity, in the order it names them. */
export function wheelsOf(ent: SimEntity): WheelSlot[] {
    return ent.slots.filter(isWheel);
}

/** What a member of a wheel is: how it is read of the Wheel, and how a value is put in it (absent: read-only). */
export interface WheelMember {
    readonly type: PType | "friction" | "spring";
    /** The Wheel's field, where the member is one as it is. */
    readonly field?: string;
    /** Read of `w`, the Wheel. */
    readonly read: (w: string) => string;
    /** What the Wheel's field is set to, for a value: Unity's own limits. */
    readonly hold?: (v: string) => string;
    /** The statement that sets it, where that's no field of its own. */
    readonly set?: (w: string, v: string) => string;
}

function field(name: string, type: PType, hold?: (v: string) => string): WheelMember {
    return { type, field: name, read: w => `${w}.${name}`, hold: hold ?? (v => v) };
}

/** A number no less than `least`, and no more than `most` where there is one: written as it is where it's a constant in range. */
function held(least: number, most?: number): (v: string) => string {
    const text = (n: number) => String(n);
    return v => {
        const known = /^-?\d+(?:\.\d+)?$/.test(v) ? Number(v) : undefined;
        if (known !== undefined && known >= least && (most === undefined || known <= most)) return v;
        return most === undefined ? `Math.Max(${v}, ${text(least)})` : `Math.Clamp(${v}, ${text(least)}, ${text(most)})`;
    };
}

export const SPRING_FIELDS: Readonly<Record<string, WheelMember>> = {
    spring: field("spring", FLOAT, held(0)),
    damper: field("damper", FLOAT, held(0)),
    targetPosition: field("targetPosition", FLOAT, held(0, 1)),
};

const long = (v: string): string => /^-?\d+$/.test(v) ? v : `long(${v})`;

export const WHEEL_MEMBERS: Readonly<Record<string, WheelMember>> = {
    center: field("center", VEC3),
    rotation: field("rotation", QUAT),
    radius: field("radius", FLOAT, held(0)),
    mass: field("mass", FLOAT, held(0.00001)),
    wheelDampingRate: field("dampingRate", FLOAT, held(0.001)),
    suspensionDistance: field("suspensionDistance", FLOAT, held(0)),
    suspensionSpring: { type: "spring", read: w => `purrWheelSpring(${w})`, set: (w, v) => `purrSetWheelSpring(${w}, ${v})` },
    forceAppPointDistance: field("forceAppPointDistance", FLOAT),
    forwardFriction: { ...field("forwardFriction", FLOAT), type: "friction" },
    sidewaysFriction: { ...field("sidewaysFriction", FLOAT), type: "friction" },
    suspensionExpansionLimited: field("expansionLimited", BOOL),
    motorTorque: field("motorTorque", FLOAT),
    brakeTorque: field("brakeTorque", FLOAT),
    steerAngle: field("steerAngle", FLOAT, held(-360, 360)),
    enabled: field("enabled", BOOL),
    layer: { type: INT, field: "category", read: w => `int(${w}.category)`, hold: long, set: (w, v) => `Box3D.SetWheelCategory(${w}, ${long(v)})` },
    mask: { type: INT, field: "mask", read: w => `int(${w}.mask)`, hold: long, set: (w, v) => `Box3D.SetWheelMask(${w}, ${long(v)})` },
    sprungMass: { type: FLOAT, read: w => `${w}.sprungMass`, set: (w, v) => `Box3D.SetSprungMass(${w}, ${v})` },
    rotationSpeed: { type: FLOAT, field: "spin", read: w => `Math.Degrees(${w}.spin)`, hold: v => `Math.Radians(${v})` },
    rpm: { type: FLOAT, read: w => `(${w}.spin * 9.549296)` }, // Radians a second: 60 / (2 * pi)
    isGrounded: { type: BOOL, read: w => `${w}.grounded` },
};

/** The methods that change the wheel, each a statement of its own. */
export const WHEEL_CHANGES: ReadonlySet<string> = new Set(["configureVehicleSubsteps", "resetSprungMasses"]);

/** A wheel's methods, in the order a message lists them. */
export const WHEEL_METHODS: readonly string[] = ["groundHit", "worldPose", ...WHEEL_CHANGES];

/** Why what other colliders have is refused of a wheel, with what to write. */
export const WHEEL_REFUSED: Readonly<Record<string, string>> = {
    mesh: "is what this machine shows, so simulated code can't use it. Set it in defineEntity; the page moves it by itself.",
    trigger: "isn't a wheel's: a wheel is a ray down to the ground, so nothing touches it. Add a collider for that.",
    offset: "is a wheel's center: use center.",
    size: "is a wheel's radius: use radius.",
    density: "isn't a wheel's: its car weighs what the Body weighs. Set the Body's mass, or the wheel's own mass for how hard it is to spin.",
    friction: "is two curves of a wheel's: use forwardFriction and sidewaysFriction.",
    bounce: "isn't a wheel's: use suspensionSpring for how it gives.",
};

/** Physics3D's values that are a wheel's, each a struct of the match's (structs.md). */
export const WHEEL_STRUCTS: Readonly<Record<string, { readonly purr: string; readonly own: "game" | "package"; readonly fields: Readonly<Record<string, PType>> }>> = {
    WheelFrictionCurve: {
        purr: "Box3D.WheelFriction", own: "package",
        fields: { extremumSlip: FLOAT, extremumValue: FLOAT, asymptoteSlip: FLOAT, asymptoteValue: FLOAT, stiffness: FLOAT },
    },
    WheelSpring: { purr: "PurrWheelSpring", own: "game", fields: { spring: FLOAT, damper: FLOAT, targetPosition: FLOAT } },
    WheelPose: { purr: "PurrWheelPose", own: "game", fields: { position: VEC3, rotation: QUAT } },
};

/** A new wheel's frictions, as the package's Wheel has them: what a partial curve in defineEntity or spawn starts from. */
export const FRICTION_DEFAULTS: Readonly<Record<string, Readonly<Record<string, string>>>> = {
    forwardFriction: { extremumSlip: "0.4", extremumValue: "1", asymptoteSlip: "0.8", asymptoteValue: "0.5", stiffness: "1" },
    sidewaysFriction: { extremumSlip: "0.2", extremumValue: "1", asymptoteSlip: "0.5", asymptoteValue: "0.75", stiffness: "1" },
};

/** A WheelHit's fields, TypeScript's name to Box3D.WheelGround's and its type. */
export const WHEEL_HIT_FIELDS: Readonly<Record<string, readonly [string, PType]>> = {
    entity: ["entity", { k: "entity", of: null }], part: ["part", { k: "entity", of: null }],
    point: ["point", VEC3], normal: ["normal", VEC3], forwardDir: ["forward", VEC3], sidewaysDir: ["sideways", VEC3],
    force: ["force", FLOAT], forwardSlip: ["forwardSlip", FLOAT], sidewaysSlip: ["sidewaysSlip", FLOAT],
};

/** What the code calls of a wheel, each written once where a game's code calls it. */
export const WHEEL_SUPPORT: Readonly<Record<string, readonly string[]>> = {
    purrGroundHit3D: [
        "// What a wheel stands on, as the last step left it: no entity in the air",
        "Box3D.WheelGround purrGroundHit3D(Physics physics, Box3D.Wheel wheel)",
        "{",
        "    physics.GroundOf(wheel, out var ground);",
        "    return ground;",
        "}",
    ],
    purrWheelSpring: [
        "PurrWheelSpring purrWheelSpring(Box3D.Wheel wheel)",
        "{",
        "    return PurrWheelSpring { spring = wheel.spring, damper = wheel.damper, targetPosition = wheel.targetPosition };",
        "}",
    ],
    purrSetWheelSpring: [
        "void purrSetWheelSpring(mut Box3D.Wheel wheel, PurrWheelSpring to)",
        "{",
        "    wheel.spring = Math.Max(to.spring, 0);",
        "    wheel.damper = Math.Max(to.damper, 0);",
        "    wheel.targetPosition = Math.Clamp(to.targetPosition, 0, 1);",
        "}",
    ],
    purrWheelPose: [
        "// Where a wheel is on its car, for where the car is now",
        "PurrWheelPose purrWheelPose(Box3D.Wheel wheel, Body car)",
        "{",
        "    Box3D.WheelPose(wheel, car.position, car.rotation, out var at, out var turned);",
        "    return PurrWheelPose { position = at, rotation = turned };",
        "}",
    ],
};

/** The struct of the match's that one of WHEEL_STRUCTS is, for the declaration that names it. */
export function wheelStruct(name: string, node: SimStruct["node"]): SimStruct {
    const of = WHEEL_STRUCTS[name]!;
    return {
        name: of.purr, said: `Physics3D.${name}`, own: of.own, node, broken: false, doc: "",
        fields: Object.entries(of.fields).map(([field, type]) => ({ name: field, type, node: node as ts.Node, doc: "" })),
    };
}
