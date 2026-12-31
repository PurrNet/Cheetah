import type { i32 } from "@purrnet/cheetah";

export const TAU = Math.PI * 2;

export const Laps = {
    count: 3,
    left(done: number) { return this.count - done; },
    isLast: (done: number) => done === 2,
};

export class Gear {
    static top: i32 = 5;
    static next(gear: number) { return Math.min(gear + 1, this.top); }
    static readonly ratio = (gear: number) => gear / Gear.top;
}
