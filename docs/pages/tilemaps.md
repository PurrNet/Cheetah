---
title: Tilemaps
features: [physics-2d]
engines: [unity, godot, godot-csharp, web]
---

Simulated code can change a tilemap's tiles: dig a tunnel, build a wall, open a door. Every machine has the same tiles, and
the colliders follow them. A rollback puts back a tile that was dug too early, and a player who joins late sees what was dug.

Set and read tiles as you do in a single-player game:

```csharp unity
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

```gdscript godot project=miner file=miner.gd
class_name Miner
extends SimulatedIdentity2D

@export var ground: TileMapLayer

var gold := 0

#@command @with_ownership
func dig(cell: Vector2i) -> void:
	var tile := ground.get_cell_tile_data(cell)
	if tile == null or ground.to_global(ground.map_to_local(cell)).distance_to(global_position) > 100.0:
		return
	gold += tile.get_custom_data("gold")
	ground.erase_cell(cell)
	_crumble()

#@view_call
func _crumble() -> void:
	(get_node("Crack") as AudioStreamPlayer2D).play()
```

```tscn godot support project=miner file=main.tscn
[gd_scene load_steps=5 format=3]

[ext_resource type="Script" path="res://miner.gd" id="1"]
[sub_resource type="PlaceholderTexture2D" id="t"]
size = Vector2(64, 64)

[sub_resource type="TileSetAtlasSource" id="s"]
texture = SubResource("t")
texture_region_size = Vector2i(64, 64)
0:0/0 = 0
0:0/0/custom_data_0 = 5

[sub_resource type="TileSet" id="ts"]
tile_size = Vector2i(64, 64)
custom_data_layer_0/name = "gold"
custom_data_layer_0/type = 2
sources/0 = SubResource("s")

[node name="Main" type="Node2D"]

[node name="Ground" type="TileMapLayer" parent="."]
tile_set = SubResource("ts")

[node name="Miner" type="Node2D" parent="." node_paths=PackedStringArray("ground")]
script = ExtResource("1")
ground = NodePath("../Ground")

[node name="Crack" type="AudioStreamPlayer2D" parent="Miner"]
```

```csharp godot-csharp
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

```ts web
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

:::unity
There's nothing to add to the tilemap. Its **Tilemap Collider 2D** says how its tiles collide, as always.

## What a tile is

A tile your code puts in is an asset, in a field: `public TileBase wall;`, then `ground.SetTile(cell, wall)`. Rule Tiles work, and
those beside a changed cell change with it. A class of your own that derives from `Tile` can hold values the match reads:

```csharp unity file=OreTile.cs
using UnityEngine;
using UnityEngine.Tilemaps;

[CreateAssetMenu]
public class OreTile : Tile
{
    public int gold = 5;
}
```

Its values are read by the cell the tile is in:

```csharp unity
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
:::

:::godot godot-csharp
There's nothing to add to the layer. Its TileSet's physics layer says how its tiles collide, as always.

## What a tile is

A tile is what your TileSet says it is. Simulated code reads its custom data layers (a bool, a number, a string, a vector or
a color), its terrain and its probability by the cell it's in.
:::

:::godot-csharp
Say what type a custom data layer has where you read it: `(int)tile.GetCustomData("gold")`. If the TileSet's layer has another
type, the build stops there and says so.
:::

:::godot godot-csharp
The match has each TileSet as the project does, so simulated code can't change one. To change a cell, give it another tile, or
another alternative of the same tile.

## Colliders

- **Tiles that touch are one surface**, slopes too, in a square, an isometric or a hexagonal TileSet. Nothing catches where two of
  them meet.
- **Ask a little inside a tile.** The outermost sixteenth of a cell stops what moves, but a point query finds nothing there. Two
  tiles that share only part of a side leave a gap inside the surface, an eighth of a cell at most. Ask near a cell's middle, or
  with a small circle.
- **What a character's slide met** is the layer: {{tile-hit}}. The cell it met is a little inside: {{tile-hit-cell}}.
- To take a whole layer out of play, set its {{tile-enabled}} to `false` in simulated code. {{tile-collision-enabled}} takes away its colliders
  alone.

## What only shows

{{tile-looks}} are how a layer looks on this machine. Set them in a {{view-method}}.

## Not in the match

- **Terrains painted by code** ({{tile-terrain}}). Set each cell's tile yourself, those beside it too. Terrains you paint in the editor
  are ordinary tiles, and work.
- **A tile that's a scene.** Make the scene in simulated code where the tile is.
- **Patterns** ({{tile-pattern}}). Keep the cells in a list of your own, and set each.
- **A layer made by code** ({{tile-new}}). Put it in a scene, and make that.
- **Another TileSet given by code.** Put the tiles a layer needs in one TileSet, or use a layer for each.
:::

:::web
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
:::
