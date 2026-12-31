# Tiles

A map of tiles that the match's code changes, in namespace `Tiles`: digging, building and doors made of tiles, with the colliders
that follow. It's what `tilemap.SetTile(cell, tile)` of Unity's C# becomes. Ordinary Purr.

```sh
purr add tiles
```

```purr
[Simulate]
void Dig(mut Tilemap map, Digger digger)
{
    int3 cell = CellOf(map.layout, digger.place);
    if (TileAt(map, cell) == Tiles.Tile.Dirt) SetTile(map, cell, default);
}
```

- `Tile` is a kind of tile, a row of data: its name, how it collides and how it lies. An engine's bake writes one for each tile of
  the project.
- `Tilemap` is a component. What a scene has in it is a row of `Cells`, which is the same for everybody, and only the chunks of 16
  by 16 cells that code changed are state. So a level nobody digs in costs nothing, and one who joins late is sent what was dug.
- `Layout` says where cells are: squares, hexagons, diamonds or staggered rows, with a gap between them or not. `PlaceOf` and
  `CellOf` go from a cell to its place and back.
- A cell may have a color, a turn and a collider of its own (`SetColor`, `SetTurn`, `SetCollider`). Another tile put over it keeps
  those its flags don't lock, as in Unity.
- A tile may look at the eight around it, as a Rule Tile does: `looks` are what it can be, and `around` says which it is.

With the Box2D package in the game, an entity with `TileColliders` and `Box2D.Pieces` collides as its tiles do:

```purr
Tilemap { layout = Layout.Squares, baked = Cells.Level };
Box2D.Body { type = Box2D.BodyType.Static };
Box2D.Pieces { friction = 0.4 };
TileColliders { all = [TileSource { }] };
```

`join` says how: each tile `Apart`, all that touch as one `Solid` surface, which nothing catches on, or only the `Outline` of that.
A collider may take in several maps, and be on a body that moves. The shapes are made again before the next step, and only those of
the chunks that changed.

A `Solid` surface is an edge, and what's inside starts a sixteenth of a cell under it, so that nothing on the surface touches it. A
point asked of in that sixteenth is in nothing. Where two tiles share only a part of a side, what's between them inside the surface is
a gap of at most an eighth of a cell, which nothing gets into. Ask by a circle wider than that, or near a cell's middle.

`map.hash` is what's in the changed chunks, and each chunk has its own, so what shows a map looks only at the chunks that are
another than it has. `differs` says which of their cells aren't as the scene has them.
