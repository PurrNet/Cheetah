// What the game and the page have both, and what only the page has: a function that no simulated code calls isn't read.
import type { i32 } from "@purrnet/cheetah";
import type { Kart } from "./kart.js";
import { TAU } from "./numbers.js";

export function clamp(value: number, low: number, high: number): number {
    return Math.min(high, Math.max(low, value));
}

export const wrapAngle = (a: number) => {
    while (a > TAU / 2) a -= TAU;
    while (a < -TAU / 2) a += TAU;
    return a;
};

/** Where `i` is in a list of `count`, round and round. */
export const wrap = (i: number, count: number): number =>
    ((i % count) + count) % count;

export default function hurt(kart: Kart, by: i32) {
    kart.hp = Math.max(0, kart.hp - by);
    if (kart.hp === 0) stop(kart);
}

function stop(kart: Kart) { kart.speed = 0; }

export async function boost(kart: Kart, by: number) {
    kart.speed += by;
    await Match.wait(1);
    kart.speed -= by;
}

export function show(text: string) { document.title = text; }
export const mean = (all: number[]) => { const add = (a: number, b: number) => a + b; return all.reduce(add, 0) / all.length; };

import { Match } from "@purrnet/cheetah";
