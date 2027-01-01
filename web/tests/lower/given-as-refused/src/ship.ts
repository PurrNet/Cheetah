// An object of a class where an interface asks for its values, to what does more than read them, or that changes before it does.
import { Simulated, simulate, type f32, type i32 } from "@purrnet/cheetah";

interface Spot { x: number; y: number }
function far(a: Spot, b: Spot): number { return Math.hypot(a.x - b.x, a.y - b.y); }
function push(a: Spot, by: number): void { a.x += by; }
function first(a: Spot, b: Spot): Spot { return a.x < b.x ? a : b; }
function same(a: Spot, b: number): boolean { const c = a; return c.x === b; }
function on(a: Spot, by: number): void { push(a, by); }

export class Ship extends Simulated {
    x: f32 = 0;
    y: f32 = 0;
    hp: i32 = 3;
    at: Spot | null = null;
    static moved(a: Spot, ship: Ship): number { ship.x += 1; return a.x; }
    private jump(): f32 { this.x += 5; return this.x; }
    private pick(): Ship { this.hp += 1; return this; }

    @simulate tick() {
        push(this, 1); // expect: PTS0001
        on(this, 1); // expect: PTS0001
        this.hp += first(this, { x: 1, y: 2 }).x > 1 ? 1 : 0; // expect: PTS0001
        if (same(this, 2)) this.hp = 3; // expect: PTS0001
        if (Ship.moved(this, this) > 3) this.hp = 6; // expect: PTS0001
        if (far(this, { x: this.jump(), y: 0 }) > 3) this.hp = 4; // expect: PTS0002
        if (far(this.pick(), { x: 0, y: 0 }) > 3) this.hp = 5; // expect: PTS0002
        this.at = this; // expect: PTS0001
    }
}
