// A TilemapCollider is one collider, however many shapes its tiles were merged into: one that code names, one that it
// doesn't, one beside another collider of its entity's, and one that is a trigger. compiler/tests/e2e/web_tilemap_once_run_test.c
// runs it
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, type i32 } from "@purrnet/cheetah";

/** What each query meets of a level: a row for each level, 20 apart. */
export class Asker extends Simulated {
    row: i32 = 0;
    trigger = false;
    rays: i32 = 0;
    casts: i32 = 0;
    first = 0;
    around: i32 = 0;

    @simulate ask() {
        const y = 20 * this.row, from = new Vec2(-2, y + 0.5), to = new Vec2(12, y + 0.5);
        this.rays = Physics2D.raycastAll(from, to, { includeSensors: this.trigger }).length;
        const met = Physics2D.castAll(new Physics2D.CircleCollider({ radius: 0.1 }), from, to, { includeSensors: this.trigger });
        this.casts = met.length;
        this.first = met.length > 0 ? met[0].fraction : -1;
        this.around = Physics2D.overlap(new Physics2D.BoxCollider({ size: new Vec2(10, 3) }), new Vec2(4, y + 1), { includeSensors: this.trigger }).length;
    }

    @on(Events.Started) static start() {
        Named.spawn({ position: new Vec2(0, 0) });
        Asker.spawn({ row: 0 });
        Unnamed.spawn({ position: new Vec2(0, 20) });
        Asker.spawn({ row: 1 });
        Beside.spawn({ position: new Vec2(0, 40) });
        Asker.spawn({ row: 2 });
        Zone.spawn({ position: new Vec2(0, 60) });
        Asker.spawn({ row: 3, trigger: true });
        for (let i = 0; i < 4; i++) Roller.spawn({ position: new Vec2(-1, 20 * i + (i < 3 ? 2.3 : 0.5)), rolls: { on: i } });
    }
}

/** Goes along a level and off its end, or through its arms. */
export class Rolls extends Simulated {
    on: i32 = 0;
    touches: i32 = 0;
    parts: i32 = 0;

    @simulate roll(body: Physics2D.Body) {
        body.velocity = new Vec2(8, this.on < 3 ? -1 : 0);
    }

    @on(Physics2D.Touched) touch() { this.touches += 1; }
    @on(Physics2D.Parted) part() { this.parts += 1; }
}

export class Doors extends Simulated {
    ticks: i32 = 0;

    @simulate swing(tiles: Physics2D.TilemapCollider) {
        this.ticks += 1;
        tiles.enabled = true;
    }
}

export class Zoned extends Simulated {
    within: i32 = 0;

    @simulate look() {
        this.within = Math.max(this.within, Physics2D.inside(this).length);
    }
}

// A floor with three arms under it: a line across the arms meets them all, and what is on the floor slides
const grid = {
    columns: 8, rows: 2, tileSize: new Vec2(1, 1),
    solid: [
        1, 1, 0, 1, 0, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1, 1,
    ],
};
export const Named = defineEntity({ body: new Physics2D.Body({ type: "static" }), doors: Doors, tiles: new Physics2D.TilemapCollider({ ...grid }) });
export const Unnamed = defineEntity({ body: new Physics2D.Body({ type: "static" }), ground: new Physics2D.TilemapCollider({ ...grid }) });
export const Beside = defineEntity({
    body: new Physics2D.Body({ type: "static" }), lamp: new Physics2D.CircleCollider({ radius: 0.1, offset: new Vec2(10, 0.5) }),
    deck: new Physics2D.TilemapCollider({ ...grid }),
});
export const Zone = defineEntity({ body: new Physics2D.Body({ type: "static" }), zoned: Zoned, area: new Physics2D.TilemapCollider({ ...grid, trigger: true }) });
export const Roller = defineEntity({
    rolls: Rolls, body: new Physics2D.Body({ fixedRotation: true }), box: new Physics2D.BoxCollider({ size: new Vec2(1.6, 0.5), friction: 0 }),
});
