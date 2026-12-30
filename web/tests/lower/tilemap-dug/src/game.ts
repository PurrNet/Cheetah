// A TilemapCollider whose tiles the match changes: dug from under what stands on it, built, asked for by its name, another
// entity's, one just spawned, a trigger's and a body's that falls. compiler/tests/e2e/web_tilemap_dug_run_test.c runs it
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, view, type i32 } from "@purrnet/cheetah";

declare function show(...values: unknown[]): void;

/** Falls onto what is under it. */
export class Ball extends Simulated {
    y = 0;

    @simulate fall(body: Physics2D.Body) {
        this.y = body.position.y;
    }
}

export class Digger extends Simulated {
    ticks: i32 = 0;
    left: i32 = 0;
    outside = false;

    @simulate dig(tiles: Physics2D.TilemapCollider, roof: Physics2D.TilemapCollider) {
        this.ticks += 1;
        if (this.ticks === 1) roof.setSolid(3, 0, true); // It starts with none
        if (this.ticks === 60) {
            for (let col = 2; col < 5; col++) tiles.setSolid(col, 1, false);
        }
        if (this.ticks === 62) tiles.setSolid(20, 1, !tiles.isSolid(20, 1)); // Built where there was a hole
        if (this.ticks === 64) {
            tiles.setSolid(-1, 0, true); // ...and nothing outside of it
            tiles.setSolid(40, 0, true);
            this.outside = tiles.isSolid(-1, 0) || tiles.isSolid(40, 0) || tiles.isSolid(0, 2);
        }
        this.left = 0;
        for (let row = 0; row < 2; row++) for (let col = 0; col < 40; col++) if (tiles.isSolid(col, row)) this.left += 1;
    }

    @view static draw(tiles: Physics2D.TilemapCollider) {
        show(tiles.isSolid(3, 1), tiles.enabled);
    }
}

/** Counts what is in its tiles, which let it through. */
export class Pool extends Simulated {
    entered: i32 = 0;

    @on(Physics2D.Touched) enter(e: Physics2D.Touched) {
        if (e.trigger) this.entered += 1;
    }

    @simulate drain(water: Physics2D.TilemapCollider) {
        if (this.entered < 0) water.enabled = false;
    }
}

export class Raft extends Simulated {
    angle = 0;
    ticks: i32 = 0;

    /** Its left end taken away, nothing holds it up there. */
    @simulate drift(body: Physics2D.Body, planks: Physics2D.TilemapCollider) {
        this.ticks += 1;
        if (this.ticks === 30) planks.setSolid(0, 0, false);
        this.angle = body.angle;
    }

    @simulate static others() {
        for (const level of Level.findAll()) if (level.digger.ticks === 100) level.tiles.enabled = false;
    }

    @on(Events.Started) static start() {
        const level = Level.spawn();
        level.tiles.setSolid(30, 1, false); // Before its first tick
        for (let i = 0; i < 4; i++) Marble.spawn({ position: new Vec2([3.5, 12.5, 20.5, 30.5][i]!, i === 2 ? 14 : 3) });
        Marble.spawn({ position: new Vec2(3.5, 12) });
        Water.spawn({ position: new Vec2(100, 0) });
        Marble.spawn({ position: new Vec2(101, 4) });
        Marble.spawn({ position: new Vec2(103.5, 4) });
        Barge.spawn({ position: new Vec2(200, 1) });
        Post.spawn({ position: new Vec2(198.4, 0.5) });
        Post.spawn({ position: new Vec2(201.6, 0.5) });
    }
}

export const Level = defineEntity({
    digger: Digger,
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({
        columns: 40, rows: 2, tileSize: new Vec2(1, 1),
        solid: [
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
        ],
        friction: 0.3,
    }),
    roof: new Physics2D.TilemapCollider({ columns: 40, rows: 1, tileSize: new Vec2(1, 1), offset: new Vec2(0, 10) }),
});

export const Water = defineEntity({
    pool: Pool,
    body: new Physics2D.Body({ type: "static" }),
    water: new Physics2D.TilemapCollider({ columns: 4, rows: 1, tileSize: new Vec2(1, 2), solid: [1, 1, 0, 0], trigger: true }),
});

export const Barge = defineEntity({
    raft: Raft,
    body: new Physics2D.Body({ type: "dynamic" }),
    planks: new Physics2D.TilemapCollider({ columns: 4, rows: 1, tileSize: new Vec2(1, 0.5), offset: new Vec2(-2, 0), solid: [1, 1, 1, 1] }),
});

export const Post = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    top: new Physics2D.BoxCollider({ size: new Vec2(0.4, 1) }),
});

export const Marble = defineEntity({
    ball: Ball,
    body: new Physics2D.Body({ type: "dynamic" }),
    round: new Physics2D.CircleCollider({ radius: 0.4 }),
});
