// A vector's add() gives another one: what it's called on isn't changed, as a Set's or an Audience's is by theirs.
import { defineEntity, Events, on, simulate, Simulated, Vec2, Vec3, type i32 } from "@purrnet/cheetah";

export interface Spot { at: Vec3; flat: Vec2; }

export class Tree extends Simulated {
    points: Vec3[] = [Vec3.zero, Vec3.right];
    flat: Vec2[] = [Vec2.zero];
    spots: Spot[] = [];
    named = new Map<i32, Vec3>();
    seen = new Set<i32>();
    sum = Vec3.zero;
    sum2 = Vec2.zero;

    @simulate grow() {
        for (const p of this.points) this.sum = p.add(Vec3.up);
        for (const p of this.flat) this.sum2 = p.add(Vec2.one);
        for (const row of this.spots) {
            this.sum = row.at.add(Vec3.up);
            this.sum2 = row.flat.add(Vec2.one);
        }
        for (const [key, p] of this.named) {
            this.sum = p.add(Vec3.up);
            this.seen.add(key);
        }
        for (const p of this.named.values()) this.sum = p.add(Vec3.up);
        const offset = Vec3.up;
        this.points = this.points.map(p => p.add(offset));
        this.points = this.points.filter(p => p.add(offset).y < 9);
        const place = this.points[0]!;
        this.sum = place.add(offset);
        this.sum = this.raised(this.sum);
    }

    raised(from: Vec3): Vec3 { return from.add(Vec3.up); }

    @on(Events.Started) static start() { Oak.spawn(); }
}

export const Oak = defineEntity({ tree: Tree });
