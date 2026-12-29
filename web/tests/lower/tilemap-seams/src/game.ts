// A flat floor and a flat wall of tiles over a layer with holes: what runs and slides along them meets no seam, and inside
// a tile is still solid. compiler/tests/e2e/web_tilemap_seams_run_test.c runs it
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, type i32 } from "@purrnet/cheetah";

export class Runner extends Simulated {
    speed = 0;
    floor = 0;
    ticks: i32 = 0;
    top = 0;
    x = 0;
    touches: i32 = 0;
    hits: i32 = 0;

    @simulate run(body: Physics2D.Body) {
        this.ticks += 1;
        this.x = this.position.x;
        body.velocity = new Vec2(this.speed, body.velocity.y);
        if (this.ticks > 60) this.top = Math.max(this.top, this.position.y - this.floor); // It has landed by then
    }

    @on(Physics2D.Touched) touch() { this.touches += 1; }
    @on(Physics2D.Hit) land() { this.hits += 1; }
}

/** Falls along the wall it pushes at. */
export class Slider extends Simulated {
    y = 0;

    @simulate slide(body: Physics2D.Body) {
        this.y = this.position.y;
        body.velocity = new Vec2(3, -4);
    }
}

export class Probe extends Simulated {
    inside: i32 = 0;
    hole: i32 = 0;

    @simulate look() {
        const dot = new Physics2D.CircleCollider({ radius: 0.1 });
        this.inside = Physics2D.overlap(dot, new Vec2(4.5, 1.5)).length;
        this.hole = Physics2D.overlap(dot, new Vec2(3.5, 0.5)).length;
    }

    @on(Events.Started) static start() {
        Probe.spawn();
        for (let i = 0; i < 8; i++) {
            const y = 20 * i;
            Ground.spawn({ position: new Vec2(0, y) });
            Smooth.spawn({ position: new Vec2(0.5, y + 2.5), runner: { speed: 6 + 2 * i, floor: y + 2.4 } });
            Ground.spawn({ position: new Vec2(100, y) });
            Rough.spawn({ position: new Vec2(100.5, y + 2.5), runner: { speed: 6 + 2 * i, floor: y + 2.4 } });
            Ground.spawn({ position: new Vec2(200, y) });
            Round.spawn({ position: new Vec2(200.5, y + 2.5), runner: { speed: 6 + 2 * i, floor: y + 2.4 } });
        }
        Wall.spawn({ position: new Vec2(300, 0) });
        Faller.spawn({ position: new Vec2(299.5, 11.5) });
    }
}

export const Ground = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({
        columns: 60, rows: 2, tileSize: new Vec2(1, 1),
        solid: [
            1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1, 1, 1, 0, 1, 1, 0, 1, 0, 1,
            0, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, 1,
            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
        ],
    }),
});
export const Wall = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({
        columns: 2, rows: 12, tileSize: new Vec2(1, 1),
        solid: [1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0],
    }),
});
export const Smooth = defineEntity({
    runner: Runner, body: new Physics2D.Body({ fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 0.8), friction: 0 }),
});
export const Rough = defineEntity({
    runner: Runner, body: new Physics2D.Body({ fixedRotation: true }), box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 0.8) }),
});
export const Round = defineEntity({
    runner: Runner, body: new Physics2D.Body({ fixedRotation: true }), ball: new Physics2D.CircleCollider({ radius: 0.4 }),
});
export const Faller = defineEntity({
    slider: Slider, body: new Physics2D.Body({ fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 0.8), friction: 0 }),
});
