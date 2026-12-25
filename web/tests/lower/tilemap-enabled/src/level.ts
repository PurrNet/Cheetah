// A TilemapCollider turned off and on: asked for by its name, another entity's, handed to a helper, read, and one that starts
// off. All of its boxes go together, and no other box does. One no code names stays on its entity.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, view } from "@purrnet/cheetah";

declare function show(...values: unknown[]): void;

export class Doors extends Simulated {
    ticks = 0;
    shut = true;

    @simulate
    swing(tiles: Physics2D.TilemapCollider, sill: Physics2D.BoxCollider, lid: Physics2D.BoxCollider) {
        lid.enabled = this.shut;
        this.ticks += 1;
        tiles.enabled = this.ticks < 60;
        this.shut = Doors.isShut(tiles) && sill.enabled;
    }

    static isShut(tiles: Physics2D.TilemapCollider): boolean {
        return tiles.enabled;
    }

    @simulate
    static all() {
        for (const level of Level.findAll()) if (!level.tiles.enabled) level.secret.enabled = !level.secret.enabled;
    }

    @on(Events.Started)
    static begin() {
        Level.spawn({ tiles: { enabled: false } });
        Ground.spawn({});
        Level.spawn({});
    }

    @view
    static draw(tiles: Physics2D.TilemapCollider) {
        show(tiles.enabled);
    }
}

export const Level = defineEntity({
    doors: Doors,
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({ columns: 3, rows: 2, tileSize: new Vec2(1, 1), solid: [1, 1, 1, 1, 0, 1] }),
    sill: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
    lid: new Physics2D.BoxCollider(),
    secret: new Physics2D.TilemapCollider({ columns: 1, rows: 1, tileSize: new Vec2(1, 1), offset: new Vec2(9, 0), solid: [1], enabled: false }),
});

export const Ground = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    floor: new Physics2D.TilemapCollider({ columns: 3, rows: 2, tileSize: new Vec2(1, 1), solid: [1, 1, 1, 1, 0, 1], friction: 0.2 }),
});
