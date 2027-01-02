import type { Door } from "./door";

export const creak = new Audio("creak.wav");

export function scoreOf(hp: number): number {
    let sum = 0;
    for (const n of [1, 2, 3]) sum += n * hp;
    return sum;
}

let asked = 0;
export function nextAsked(): number {
    return ++asked;
}

export function frame(doors: readonly Door[], ms: number) {
    for (const door of doors) door.update(ms / 1000);
}
