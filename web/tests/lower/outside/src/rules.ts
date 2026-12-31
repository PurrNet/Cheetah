import { Vec3, type i32 } from "@purrnet/cheetah";

export enum Kind { Rat, Orc }
export const SPEED = 4.5;
export const BACK = -SPEED;
export const TICKS: i32 = 60;

/** A type of its own, which `RULES` has: the match can be given one whole. */
export interface Rules { speed: number; lives: i32; at: Vec3; gaps: number[]; kind: Kind; title: string }
export const RULES: Rules = { speed: SPEED * 2, lives: 3, at: new Vec3(0, SPEED, 0), gaps: [0.5, 1], kind: Kind.Orc, title: `Wave of ${TICKS / 60}` };
export default { turns: 5 };
export class Limits { static readonly TOP = Math.PI * 2; static readonly LIST = [1, 2]; }
