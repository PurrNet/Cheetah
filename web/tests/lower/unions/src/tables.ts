import { Vec3, type i32 } from "@purrnet/cheetah";

export type Kind = "rat" | "orc";
export enum Walk { Slow, Fast }
export enum Side { Left = "left", Right = "right" }
export interface Stat { hp: i32; name: string; gaps: number[]; at?: Vec3 }
export const STATS: Record<Kind, Stat> = { rat: { hp: 1, name: "Rat", gaps: [1] }, orc: { hp: 2, name: "Orc", gaps: [], at: new Vec3(0, 1, 0) } };
export const SPEEDS = { rat: 1.5, orc: 3 };
export const NAMES: { readonly [walk in Walk]: string } = { [Walk.Slow]: "slow", [Walk.Fast]: "fast" };
export const PRICES: { [level: number]: i32 } = { 1: 10, 2: 25 };
export const DAMAGE: Record<Kind, Partial<Record<Kind, number>>> = { rat: { orc: 0.5 }, orc: { rat: 2, orc: 1 } };
export const CONFIG = { stats: STATS, turns: { left: -1, right: 1 } } as const;
