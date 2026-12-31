<!-- Written by the framework's docs tool from its shared page tilemaps.md: edit that page and write it again, not this file. -->

# Tilemaps

Simulated code can change a tilemap's tiles: dig a tunnel, build a wall, open a door. Every machine has the same tiles, and
the colliders follow them. A rollback puts back a tile that was dug too early, and a player who joins late sees what was dug.

Set and read tiles as you do in a single-player game:

```ts
import { command, defineEntity, Physics2D, Simulated, Vec2, viewCall, withOwnership, type i32 } from "@purrnet/cheetah";

export class Miner extends Simulated {
    dug: i32 = 0;

    @command @withOwnership dig(col: i32, row: i32, body: Physics2D.Body) {
        for (const cave of Cave.findAll()) {
            const middle = cave.body.position.add(new Vec2(col + 0.5, row + 0.5));
            if (!cave.ground.isSolid(col, row) || middle.distance(body.position) > 2) continue;
            cave.ground.setSolid(col, row, false);
            this.dug += 1;
            this.crumble();
        }
    }

    @viewCall crumble() {
        new Audio("crumble.ogg").play();
    }
}

export const Cave = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    ground: new Physics2D.TilemapCollider({
        columns: 8, rows: 3, tileSize: new Vec2(1, 1),
        solid: [
            1, 1, 1, 1, 1, 1, 1, 1, // The lowest row
            1, 1, 1, 1, 1, 1, 1, 1,
            1, 1, 0, 0, 0, 1, 1, 1,
        ],
    }),
});

export const Digger = defineEntity({
    miner: Miner,
    body: new Physics2D.Body({ fixedRotation: true }),
    box: new Physics2D.BoxCollider({ size: new Vec2(0.8, 0.8) }),
});
```

There's nothing to add to the `Physics2D.TilemapCollider`: call `setSolid` on it by the name `defineEntity` gives it.

## What a tile is

A cell is solid or it isn't. `isSolid(col, row)` says which, and `setSolid(col, row, solid)` changes it. Cell `(col, row)` has
its lowest corner at `offset + (col, row) * tileSize` from its body, and a fraction is the cell it's in, so
`isSolid(at.x, at.y)` works with a point in tiles of one meter. What's outside the grid stays empty.

- **For a level that code builds**, leave `solid` out: every cell starts empty.
- **For what else a tile holds**, such as its gold, keep a list in a field of your own, at `row * columns + col`.

## Colliders

- **Tiles that touch are one surface** on a static or a kinematic body, and nothing catches where two of them meet. A trigger's tiles,
  and a dynamic body's, are boxes side by side.
- **Ask a little inside a tile.** The outermost sixteenth of a cell stops what moves, but a point query finds nothing there. Ask near a
  cell's middle, or with a small circle.
- A tilemap can be on a body that moves, such as a raft. Dig a hole in it and the body has the hole.
- `enabled` turns all of its tiles off and on at once.

## Drawing it

The page draws the tiles. `isSolid` says what's there now in a `@view` method and in the page's own code
(`sim.entities(Cave)[0].ground.isSolid(col, row)`), after a rollback too. The collider's `solid` list is the level as you wrote it.
