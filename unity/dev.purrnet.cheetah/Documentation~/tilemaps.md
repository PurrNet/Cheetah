<!-- Written by the framework's docs tool from its shared page tilemaps.md: edit that page and write it again, not this file. -->

# Tilemaps

Simulated code can change a tilemap's tiles: dig a tunnel, build a wall, open a door. Every machine has the same tiles, and
the colliders follow them. A rollback puts back a tile that was dug too early, and a player who joins late sees what was dug.

Set and read tiles as you do in a single-player game:

```csharp
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

public partial class Miner : SimulatedIdentity
{
    public Tilemap ground;
    public ParticleSystem dust;
    public int dug;

    [Command, WithOwnership]
    public void Dig(Vector3Int cell)
    {
        Vector3 middle = ground.GetCellCenterWorld(cell);
        if (!ground.HasTile(cell) || Vector3.Distance(middle, transform.position) > 2f) return;
        ground.SetTile(cell, null);
        dug++;
        Crumble(middle);
    }

    [ViewCall]
    void Crumble(Vector3 at) => Instantiate(dust, at, Quaternion.identity);
}
```

There's nothing to add to the tilemap. Its **Tilemap Collider 2D** says how its tiles collide, as always.

## What a tile is

A tile your code puts in is an asset, in a field: `public TileBase wall;`, then `ground.SetTile(cell, wall)`. Rule Tiles work, and
those beside a changed cell change with it. A class of your own that derives from `Tile` can hold values the match reads:

```csharp
using UnityEngine;
using UnityEngine.Tilemaps;

[CreateAssetMenu]
public class OreTile : Tile
{
    public int gold = 5;
}
```

Its values are read by the cell the tile is in:

```csharp
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

public partial class Drill : SimulatedIdentity
{
    public Tilemap ground;
    public TileBase rubble;
    public int gold;

    [Simulate]
    void Work()
    {
        Vector3Int cell = ground.WorldToCell(transform.position);
        var ore = ground.GetTile<OreTile>(cell);
        if (ore == null) return;
        gold += ore.gold;
        ground.SetTile(cell, rubble);
    }
}
```

## Colliders

- **With a Composite Collider 2D** the tiles are one surface, and nothing catches where two of them meet.
- **Without one**, each tile is a polygon of its own. A box sliding over them can catch on the seams.
- **Ask a little inside a tile.** With a Composite Collider 2D set to Polygons, the outermost sixteenth of a cell stops what
  moves, but `OverlapPoint` finds nothing there. Two tiles that share only part of a side leave a gap inside the surface, an eighth
  of a cell at most. Ask near a cell's middle, or use `OverlapCircle`.
- A tilemap can be on a body that moves, such as a raft. Dig a hole in it and the body has the hole.

## What only shows

`color`, `SetAnimationTime` and the tilemap's renderer change how it looks on this machine. Use them in a `View(() => ...)` or a
`[View]` method. A tilemap that no simulated code names is Unity's alone, apart from its colliders.

## Not in the match

- **A tile's Default Game Object.** Spawn a prefab for a tile that needs an object, and keep it in a field.
- **`InsertCells` and `DeleteCells`.** Read the tiles with `GetTilesBlock`, and put them where they go with `SetTilesBlock`.
- **A tile made by code** (`ScriptableObject.CreateInstance<Tile>()`). Make it an asset in the Project window.
- **A field typed `GridLayout`.** Say which it is: `Grid` or `Tilemap`.
