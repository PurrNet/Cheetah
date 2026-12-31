import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2 } from "@purrnet/cheetah";

export class Digger extends Simulated {
    @simulate
    dig(tiles: Physics2D.TilemapCollider) {
        const same = tiles;
        same.setSolid(0, 0, false); // expect: PTS0002 includes: is a copy here, which has none of its tiles
    }

    @on(Events.Started)
    static begin() {
        const level = Level.spawn();
        const tiles = level.tiles;
        tiles.setSolid(0, 0, false); // expect: PTS0002 includes: like level.tiles.setSolid(...)
    }

    @on(Events.Started)
    static more() {
        Shell.spawn();
    }
}

export const Level = defineEntity({
    digger: Digger,
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({ columns: 1, rows: 1, tileSize: new Vec2(1, 1), solid: [1] }),
});

export const Shell = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    unbuilt: new Physics2D.TilemapCollider({ columns: 1, rows: 1, tileSize: new Vec2(1, 1) }), // expect: PTS0002 includes: unbuilt.setSolid(col, row, true)
});
