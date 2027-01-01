import { defineEntity, Physics2D, Simulated, Vec3, type f32, type i32 } from "@purrnet/cheetah";

export enum Kind { Slow = 1, Fast = 2 }
export const SPEED = 3;
export const NAMES = ["a", "b"];
export type Shot = { at: Vec3; by: i32 };

export function clamp(v: f32, top: f32): f32 { return v > top ? top : v; }

export class Bag {
    static made: i32 = 0;
    n: i32 = 1;
    static of(n: i32): Bag { const bag = new Bag(); bag.n = n; return bag; }
    add(by: i32): void { this.n += by; }
}

export class Bullet extends Simulated {
    static made: i32 = 0;
    kind = Kind.Slow;
    constructor(public n: i32 = 1) { super(); Bullet.made++; }
    static total(): i32 { return Bullet.made; }
    hit(by: i32): void { this.n -= by; }
}

export const BulletEntity = defineEntity({ bullet: Bullet, body: new Physics2D.Body(), ball: new Physics2D.CircleCollider() });
