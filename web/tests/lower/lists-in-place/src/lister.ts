// A list read where it's written, by a method, an index or a loop: no place says its type, so its items do. Whole
// numbers are i32s where an i32 is looked for, and go where one is needed as they are.
import { defineEntity, Events, on, Physics3D, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export enum Mood { Wander, Chase = 3, Rest }

export class Lister extends Simulated {
    hp: i32 = 2;
    speed = 0;
    mood = Mood.Wander;
    team = "red";
    rival: Lister | null = null;
    ally: Lister | null = null;
    found: i32 = 0;

    @on(Events.Started)
    static start() { Bare.spawn(); Ball.spawn(); }

    heal(): i32 { this.hp += 1; return this.hp; }

    @simulate finds() {
        this.found = 0;
        if ([1, 2].includes(this.hp)) this.found += 1;
        if (![1, 2].includes(this.speed)) this.found += 1;
        if ([1, 2.5].includes(this.speed)) this.found += 1;
        if ([1, 2.5].includes(this.hp)) this.found += 1;
        if ([Mood.Chase, Mood.Rest].includes(this.mood)) this.found += 1;
        if (["red", "blue"].includes(this.team)) this.found += 1;
        if ([this.rival, this.ally].includes(this)) this.found += 1;
        if ([null, this.ally].includes(this.rival)) this.found += 1;
        if ([Vec3.zero, Vec3.up].includes(this.position)) this.found += 1;
        if ([this.hp, 2].includes(this.heal())) this.found += 1;
        if ([3, 2, 1].indexOf(this.hp) > 0) this.found += 1;
        if ([1, 2].some(n => n > this.speed)) this.found += 1;
        if (new Set<i32>([1, 2]).has(this.hp)) this.found += 1;
        while ([1, 2].includes(this.hp)) this.hp++;
        this.speed = [1, 2].includes(this.hp) ? 1 : 0;
    }

    @simulate meets(body: Physics3D.Body) {
        if (["dynamic", "kinematic"].includes(body.type)) this.found += 1;
    }

    @simulate reads() {
        this.speed = [10, 20, 30][this.hp]!;
        this.hp = [10, 20, 30][this.hp]!;
        this.speed = [10, 20].length;
        for (const n of [4, 5]) this.speed += n;
        for (const n of [4, 5]) this.hp += n;
        for (const n of [this.hp, 5]) this.hp += n;
        for (const word of ["a", "b"]) this.team += word;
        for (const other of [this.rival, this.ally]) {
            if (other !== null) other.hp = 0;
        }
        // A number's list stays one, whatever its items are
        this.speed = ([1, 2] as number[])[0]! / 2;
        this.speed = ([this.hp] as number[])[0]! / 2;
        this.speed = [this.hp, 2][0]! / 2;
        this.speed = [this.hp, 0.5][0]! / 2;
        if (([1, 2] as i32[]).includes(this.hp)) this.found += 1;
        if ([1, 2].map(n => n * 2).includes(4)) this.found += 1;
    }
}

export const Ball = defineEntity({ lister: Lister, body: new Physics3D.Body({ type: "dynamic" }) });
export const Bare = defineEntity({ lister: Lister });
