<!-- Written by the framework's docs tool from its shared page tilemaps.md: edit that page and write it again, not this file. -->

# Tilemaps

Simulated code can change a tilemap's tiles: dig a tunnel, build a wall, open a door. Every machine has the same tiles, and
the colliders follow them. A rollback puts back a tile that was dug too early, and a player who joins late sees what was dug.

Set and read tiles as you do in a single-player game:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Miner : SimulatedIdentity2D
{
    [Export] public TileMapLayer Ground;
    [Export] public AudioStreamPlayer2D Crack;

    public int Gold;

    [Command, WithOwnership]
    public void Dig(Vector2I cell)
    {
        TileData tile = Ground.GetCellTileData(cell);
        if (tile == null || Ground.ToGlobal(Ground.MapToLocal(cell)).DistanceTo(GlobalPosition) > 100f) return;
        Gold += (int)tile.GetCustomData("gold");
        Ground.EraseCell(cell);
        Crumble();
    }

    [ViewCall]
    void Crumble() => Crack.Play();
}
```

There's nothing to add to the layer. Its TileSet's physics layer says how its tiles collide, as always.

## What a tile is

A tile is what your TileSet says it is. Simulated code reads its custom data layers (a bool, a number, a string, a vector or
a color), its terrain and its probability by the cell it's in.

Say what type a custom data layer has where you read it: `(int)tile.GetCustomData("gold")`. If the TileSet's layer has another
type, the build stops there and says so.

The match has each TileSet as the project does, so simulated code can't change one. To change a cell, give it another tile, or
another alternative of the same tile.

## Colliders

- **Tiles that touch are one surface**, slopes too, in a square, an isometric or a hexagonal TileSet. Nothing catches where two of
  them meet.
- **Ask a little inside a tile.** The outermost sixteenth of a cell stops what moves, but a point query finds nothing there. Two
  tiles that share only part of a side leave a gap inside the surface, an eighth of a cell at most. Ask near a cell's middle, or
  with a small circle.
- **What a character's slide met** is the layer: `hit.GetCollider() as TileMapLayer`. The cell it met is a little inside: `Ground.LocalToMap(Ground.ToLocal(hit.GetPosition() - hit.GetNormal()))`.
- To take a whole layer out of play, set its `Enabled` to `false` in simulated code. `CollisionEnabled` takes away its colliders
  alone.

## What only shows

`Visible`, `Modulate` and `ZIndex` are how a layer looks on this machine. Set them in a `[View]` method (or unmarked `_Process`).

## Not in the match

- **Terrains painted by code** (`SetCellsTerrainConnect`, `SetCellsTerrainPath`). Set each cell's tile yourself, those beside it too. Terrains you paint in the editor
  are ordinary tiles, and work.
- **A tile that's a scene.** Make the scene in simulated code where the tile is.
- **Patterns** (`GetPattern`, `SetPattern`). Keep the cells in a list of your own, and set each.
- **A layer made by code** (`new TileMapLayer()`). Put it in a scene, and make that.
- **Another TileSet given by code.** Put the tiles a layer needs in one TileSet, or use a layer for each.
