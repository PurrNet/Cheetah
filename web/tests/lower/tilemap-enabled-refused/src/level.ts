import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2 } from "@purrnet/cheetah";

export class Doors extends Simulated {
    @simulate
    swing(door: Physics2D.TilemapCollider) { // expect: PTS0004 includes: by the name defineEntity gives it: tiles
        door.enabled = false;
    }

    @on(Events.Started)
    static begin() {
        // @ts-expect-error what tiles there are is the definition's
        Level.spawn({ tiles: { friction: 0.1 } }); // expect: PTS0002 includes: laid out when the game is built
    }
}

export const Level = defineEntity({
    doors: Doors,
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({ columns: 1, rows: 1, tileSize: new Vec2(1, 1), solid: [1] }),
});
