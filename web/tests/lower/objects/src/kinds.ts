// Types and objects with no name, which the other file gives to its own.
import { type i32 } from "@purrnet/cheetah";

export interface Cell { x: i32; y: i32 }
export const WAVES = [{ count: 3, gap: 0.5 }, { count: 8, gap: 1 }];
export const STATS = { rat: { hp: 3, name: "rat" }, orc: { hp: 9, name: "orc" } };
export const CONFIG = { ship: { size: 20, at: { x: 1.5, y: 2 } }, drops: [{ kind: "gem", left: 2 }] };
export const span = (list: i32[]) => {
    let min = 99, max = -99;
    for (const v of list) { min = Math.min(min, v); max = Math.max(max, v); }
    return { min, max };
};
