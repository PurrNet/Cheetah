// A match that counts in the page's pixels, y down, as Phaser and PixiJS do: `purr({ pixels: true })`. The match says it in
// its settings, which the page's packages read, and here the 2D physics is told what a meter is in it, as a Godot 2D game
// tells it (purr_lower_scene.gd, PIXELS).

import { NAV_PARTS } from "./agents.js";
import type { Classes } from "./classes.js";
import { problemAt, type Problem } from "./model.js";
import { markPhysics, PACKAGE } from "./physics.js";

/** How many pixels a meter is, as in Godot's 2D. */
const METER = 100;

/** The match's settings of it. Its y goes down, so it isn't right-handed as a page's other matches are. */
export const PIXELS_SETTINGS: readonly string[] = ["yDown = true;", `meter = ${METER};`];

const DENSITY = `${1 / (METER * METER)}`;

/**
 * What a part of the 2D physics has where the game leaves it out: what it has in a match in meters, as this one counts it. A
 * collider with no size is a meter wide, and weighs what it does there.
 */
const DEFAULTS: Readonly<Record<string, Readonly<Record<string, string>>>> = {
    Body: { sleepSpeed: `${0.05 * METER}.0` },
    Box: { size: `float2(${METER}.0, ${METER}.0)`, density: DENSITY },
    Circle: { radius: `${0.5 * METER}.0`, density: DENSITY },
    Capsule: { a: `float2(0.0, -${0.5 * METER}.0)`, b: `float2(0.0, ${0.5 * METER}.0)`, radius: `${0.5 * METER}.0`, density: DENSITY },
    Polygon: { density: DENSITY },
    Segment: { a: `float2(-${0.5 * METER}.0, 0.0)`, b: `float2(${0.5 * METER}.0, 0.0)` },
    Pieces: { density: DENSITY },
    DistanceJoint: { length: `${METER}.0` },
};

/** Adds to `fields`, each `name = value`, what `component` has of its own in a match that counts in pixels. */
export function pixelsDefaults(component: string, fields: string[]): void {
    for (const [name, value] of Object.entries(DEFAULTS[component] ?? {})) {
        if (!fields.some(field => field.startsWith(`${name} = `))) fields.push(`${name} = ${value}`);
    }
}

/** What the 2D physics is told, before anything of the game's own: a game's `Physics2D.gravity = ...` comes after it. */
export const PIXELS_PHYSICS: readonly string[] = [
    `// The match counts in pixels, y down: a meter is ${METER} of them. Said before each step, as a machine that joins from a`,
    "// snapshot never had the start below",
    `[Before(${PACKAGE}PhysicsStages.Step)]`,
    "system purrPixels()",
    "{",
    `    ${PACKAGE}UseLengthUnits(${METER}.0);`,
    "}",
    "",
    "event(EarlySpawned) purrPixels_start(with Main, mut Physics purrPhysics)",
    "{",
    `    purrPhysics.gravity = float2(0.0, ${10 * METER}.0);`,
    `    purrPhysics.contactSpeed = ${3 * METER}.0;`,
    `    purrPhysics.bounceSpeed = ${METER}.0;`,
    `    purrPhysics.hitSpeed = ${METER}.0;`,
    "}",
].map(markPhysics);

/** Why a game can't count in pixels: what it uses is 3D's. */
export function pixelsRefused(classes: Classes): Problem | null {
    const nav = [...classes.usesNav][0];
    const used = classes.physics === 3 ? "Physics3D" : nav && NAV_PARTS[nav].name;
    const at = classes.physics === 3 ? classes.physicsOrigin : classes.navOrigin;
    return used && at ? problemAt("PTS0002", at, `A game that counts in pixels can't use ${used}. Remove \`pixels\` from purr() in your Vite config.`) : null;
}
