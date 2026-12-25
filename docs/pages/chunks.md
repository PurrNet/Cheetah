---
title: Endless worlds
features: [chunks]
---

`Chunks` cuts an endless world into cubes of one size, and keeps only the ones near a player. A **viewer**, on a
player's entity, keeps the chunks around it loaded for that player. A chunk is made when a viewer comes near, and you
fill it. Once nobody has been near it for a while, it goes, and you empty it. Each player is sent only the chunks near
their viewers, with what you put in them.

:::unity godot-csharp
Put one `WorldStreamer` in the scene. The plain `Spawn` below creates only the components you give it.
An empty `Explorer : SimulatedIdentity` and a `PurrChunkViewer` alone have no position and load **zero**
chunks. Add the simulation's `Builtins.Transform` even at the origin. With the radius below, the viewer
loads 75 chunks (5 x 3 x 5) and `Fill` puts islands in the 25 on layer zero.
:::

:::unity
Give `Island : SimulatedIdentity` a `public string chunkKey;` field. For a ship with a view, see [Streaming around a player prefab](#streaming-around-a-player-prefab).
:::

:::godot-csharp
Give `Island : SimulatedIdentity` a `public string ChunkKey;` field. For a player node, see [Streaming around a packed scene](#streaming-around-a-packed-scene).
:::

```csharp unity
public class WorldStreamer : SimulatedIdentity
{
    [On<Events.EarlySpawned>]
    void Configure()
    {
        Chunks.Size = 16f;     // a chunk's side, in metres
        Chunks.Linger = 60;    // ticks a chunk stays after everybody has left it
    }

    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined e)
    {
        if (e.rejoined) return;   // they came back, and their explorer is still there

        // The player's entity: two chunks to each side, one up and down, kept loaded around it
        Spawn(new Explorer(),
            new PurrNet.Cheetah.Builtins.Transform { localPosition = new Unity.Mathematics.float3(0, 0, 0) },
            new PurrChunkViewer { player = e.player, radius = new Vector3Int(2, 1, 2) });
    }

    [On<Chunks.Loading>]
    void Fill(Chunk chunk)
    {
        if (chunk.At.y != 0) return;
        Spawn(new Island { chunkKey = chunk.Key }, inChunk: chunk);   // sent only to players near the chunk
    }

    [On<Chunks.Unloading>]
    void Empty(Chunk chunk)
    {
        foreach (var island in FindAll<Island>())
            if (island.chunkKey == chunk.Key)
                Destroy(island.gameObject);
    }
}
```

```gdscript godot file=world_streamer.gd
class_name WorldStreamer
extends SimulatedIdentity

@export var island_scene: PackedScene
static var loaded := 0


func _ready() -> void:
	Simulated.on(early_spawned, _configure)
	Simulated.on(Chunks.loading, _fill)
	Simulated.on(Chunks.unloading, _empty)


func _configure() -> void:
	Chunks.size = 16.0     # a chunk's side, in metres
	Chunks.linger = 60     # ticks a chunk stays after everybody has left it


func _fill(chunk: Chunks.Chunk) -> void:
	if chunk.at.y != 0:
		return
	loaded += 1
	var island := island_scene.instantiate() as Island
	island.position = chunk.center
	island.chunk_key = chunk.key
	Chunks.attach(island, chunk)      # sent only to players near the chunk
	add_child(island)


func _empty(chunk: Chunks.Chunk) -> void:
	loaded -= 1
	for island in Simulated.find_all(Island):
		if island.chunk_key == chunk.key:
			island.queue_free()
```

```tscn godot support file=island.tscn
[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://island.gd" id="1"]

[node name="Island" type="Node3D"]
script = ExtResource("1")
```

```tscn godot support file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://world_streamer.gd" id="1"]
[ext_resource type="PackedScene" path="res://island.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="WorldStreamer" type="Node3D" parent="."]
script = ExtResource("1")
island_scene = ExtResource("2")
```

```csharp godot-csharp file=WorldStreamer.cs
public partial class WorldStreamer : SimulatedIdentity
{
    [On<Events.EarlySpawned>]
    void Configure()
    {
        Chunks.Size = 16f;     // a chunk's side, in metres
        Chunks.Linger = 60;    // ticks a chunk stays after everybody has left it
    }

    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined e)
    {
        if (e.Rejoined) return;   // they came back, and their explorer is still there

        // The player's entity: two chunks to each side, one up and down, kept loaded around it
        Spawn(new Explorer(),
            new PurrNet.Cheetah.Builtins.Transform { localPosition = Vector3.Zero },
            new PurrChunkViewer { Player = e.Player, Radius = new Vector3I(2, 1, 2) });
    }

    [On<Chunks.Loading>]
    void Fill(Chunk chunk)
    {
        if (chunk.At.Y != 0) return;
        Spawn(new Island { ChunkKey = chunk.Key }, inChunk: chunk);   // sent only to players near the chunk
    }

    [On<Chunks.Unloading>]
    void Empty(Chunk chunk)
    {
        foreach (var island in FindAll<Island>())
            if (island.ChunkKey == chunk.Key)
                Destroy(island.Entity);
    }
}
```

```ts web file=world-streamer.ts
import { Chunk, Chunks, Events, on, Simulated } from "@purrnet/cheetah";
import { Explorer } from "./explorer.js";
import { Island } from "./island.js";

export class WorldStreamer extends Simulated {
    @on(Events.Started)
    static start() {
        Chunks.size = 16;      // a chunk's side, in metres
        Chunks.linger = 60;    // ticks a chunk stays after everybody has left it
    }

    @on(Events.PlayerJoined)
    static join(e: Events.PlayerJoined) {
        for (const theirs of Explorer.findAll())
            if (theirs.owner === e.player) return;   // they came back, and still have it

        Explorer.spawn({ owner: e.player });
    }

    @on(Chunks.Loading)
    static fill(chunk: Chunk) {
        if (chunk.at.y !== 0) return;
        Island.spawn({ chunkKey: chunk.key, position: chunk.center, inChunk: chunk });   // sent only to players near the chunk
    }

    @on(Chunks.Unloading)
    static empty(chunk: Chunk) {
        for (const island of Island.findAll())
            if (island.chunkKey === chunk.key) island.destroy();
    }
}
```

```csharp unity support
public class Island : SimulatedIdentity
{
    public string chunkKey;
}
```

```csharp unity support
public class Explorer : SimulatedIdentity { }
```

```gdscript godot support file=island.gd
class_name Island
extends SimulatedIdentity

var chunk_key := ""
```

```csharp godot-csharp support file=Island.cs
public partial class Island : SimulatedIdentity
{
    public string ChunkKey;
}
```

```csharp godot-csharp support file=Explorer.cs
public partial class Explorer : SimulatedIdentity { }
```

```ts web support file=island.ts
import { Simulated } from "@purrnet/cheetah";

export class Island extends Simulated {
    chunkKey = "";
}
```

```cpp unreal
UCLASS()
class AIslet : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatchChunk Chunk;
};

UCLASS()
class AExplorer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrChunkViewerComponent> Viewer;

	AExplorer()
	{
		Viewer = CreateDefaultSubobject<UPurrChunkViewerComponent>(TEXT("Viewer"));   // #include "PurrChunkViewer.h"
		Viewer->Radius = FIntVector(2, 2, 1);                    // two chunks to each side, one up and down
	}
};

UCLASS()
class AWorldStreamer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(EarlySpawned) void Configure()
	{
		Chunks::SetSize(1600);                                   // a chunk's side, in centimeters
		Chunks::SetLinger(60);                                   // ticks a chunk stays after everybody has left it
	}

	ON(PlayerJoined) void Join(FPlayerID Player)
	{
		for (AExplorer* Theirs : Match::FindAll<AExplorer>())
		{
			if (Theirs->OwnerId == Player) return;               // they came back, and still have it
		}

		AExplorer* One = Match::Spawn<AExplorer>(FVector::ZeroVector);
		One->GiveOwnership(Player);                              // whose chunks its viewer keeps
	}

	ON(ChunkLoading) void Fill(const FChunkLoading& Loading)
	{
		if (Loading.Chunk.At.Z != 0) return;
		AIslet* Islet = Match::Spawn<AIslet>(Loading.Chunk.Center());
		Islet->Chunk = Loading.Chunk;
		Chunks::Attach(Islet, Loading.Chunk);                    // sent only to players near the chunk
	}

	ON(ChunkUnloading) void Empty(const FChunkUnloading& Unloading)
	{
		for (AIslet* Islet : Match::FindAll<AIslet>())
		{
			if (Islet->Chunk.Key() == Unloading.Chunk.Key()) Islet->Destroy();
		}
	}
};
```

:::godot web
The player's own entity is the viewer, for its owner:

```gdscript godot file=explorer.gd
class_name Explorer
extends SimulatedIdentity


func _ready() -> void:
	Simulated.on(early_spawned, _watch)


func _watch() -> void:
	# Two chunks to each side, one up and down, kept loaded around this node
	Chunks.set_viewer(self, owner_id, Vector3i(2, 1, 2))
```

```ts web file=explorer.ts
import { Chunks, Events, Int3, on, Simulated } from "@purrnet/cheetah";

export class Explorer extends Simulated {
    @on(Events.EarlySpawned)
    watch() {
        // Two chunks to each side, one up and down, kept loaded around this entity
        Chunks.setViewer(this, this.owner, new Int3(2, 1, 2));
    }
}
```
:::

:::godot
Spawn `Explorer` as in [Spawning](spawning.md), with its owner given. In the two functions a chunk calls, count with
`static var`s or emit a signal: the node's own fields can't be changed beside a spawn there.
:::

:::godot-csharp
## Streaming around a packed scene

Use this streamer in place of the first one. Save each class in its own file. Make two scenes with
`Explorer` and `Island` on their respective Node3D roots. Assign both packed scenes on the streamer.
The player scene supplies the transform. Set position and ownership before `AddSibling`, then add the
viewer in the player's own `EarlySpawned` handler so it can read that owner.

```csharp godot-csharp project=packed file=Explorer.cs
public partial class Explorer : SimulatedIdentity
{
    [On<Events.EarlySpawned>]
    void Watch()
    {
        AddComponent(new PurrChunkViewer { Player = OwnerId, Radius = new Vector3I(1, 0, 0) });
    }
}
```

Keep the chunk key on the island so the streamer can remove it on unload.

```csharp godot-csharp project=packed file=Island.cs
public partial class Island : SimulatedIdentity
{
    public string ChunkKey;
}
```

Call `Chunks.Attach` after adding the island to the scene. The rule covers that entity only.
If a nested sign has its own simulated identity, attach it to the chunk too. Parenting alone
can leave the sign visible to players who cannot see the island.

```csharp godot-csharp project=packed file=WorldStreamer.cs
public partial class WorldStreamer : SimulatedIdentity
{
    [Export] public PackedScene ExplorerScene;
    [Export] public PackedScene IslandScene;

    [On<Events.EarlySpawned>]
    void Configure() => Chunks.Size = 16f;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        foreach (var theirs in FindAll<Explorer>())
            if (theirs.OwnerId == e.Player) return;   // they came back, and still have it

        var player = ExplorerScene.Instantiate<Explorer>();
        player.Position = Vector3.Zero;
        player.GiveOwnership(e.Player);
        AddSibling(player);
    }

    [On<Chunks.Loading>]
    void Fill(Chunk chunk)
    {
        var island = IslandScene.Instantiate<Island>();
        island.Position = chunk.Center;
        island.ChunkKey = chunk.Key;
        AddSibling(island);
        Chunks.Attach(island, chunk);
    }

    [On<Chunks.Unloading>]
    void Empty(Chunk chunk)
    {
        foreach (var island in FindAll<Island>())
            if (island.ChunkKey == chunk.Key)
                island.QueueFree();
    }
}
```

This loads the player's chunk and its two X neighbours. To check a private component on a visible
island, use `island.TryGetComponent(out Secret secret)` in a native view on the guest. The listen host
has every component. See the [native view example](visibility.md).
:::

:::unreal
Put one `WorldStreamer` in the level. A **Purr Chunk Viewer** can be added in a Blueprint's Details too: its **Radius** and
**Dimension** are there, and it keeps chunks for the player who owns its Actor. In a graph the events are **Match Event Chunk
Loading** and **Chunk Unloading**.
:::

:::unity
## Streaming around a player prefab

The prefab supplies the transform at the position passed to `Instantiate`. Keep one `WorldStreamer` in the scene. Keep its `Configure` and `Empty` methods above. Replace
`Join` and `Fill` with the fields and methods below. Make two prefabs and drag their root components into
the corresponding fields on the streamer.

1. Put `Ship` and `PurrChunkViewer` on the first root. Set **Radius** to (2, 0, 2) for one horizontal
   layer. Save the script below as `Ship.cs`.
2. Put `Island` on the second root. Give that class a `public string chunkKey;` field so `Empty` can find it.

```csharp unity
using PurrNet;
using PurrNet.Cheetah;

public class Ship : SimulatedIdentity
{
    public PlayerID player;

    [On<Events.EarlySpawned>]
    void Watch()
    {
        GetComponent<PurrChunkViewer>().player = player;
    }
}
```

Add the prefab references and handlers to your streamer.

```csharp unity fragment
// Inside WorldStreamer
public Ship shipPrefab;
public Island islandPrefab;

[On<Events.PlayerJoined>]
void Join(Events.PlayerJoined e)
{
    foreach (var theirs in FindAll<Ship>())
        if (theirs.player == e.player) return;   // they came back, and still have it

    var ship = Instantiate(shipPrefab, Vector3.zero, Quaternion.identity);
    ship.player = e.player;
    ship.GiveOwnership(e.player);
}

[On<Chunks.Loading>]
void Fill(Chunk chunk)
{
    if (chunk.At.y != 0) return;
    string key = chunk.Key;
    var shore = chunk.Center;
    shore.y = 0f;
    var island = Instantiate(islandPrefab, shore, Quaternion.identity);
    island.chunkKey = key;
    Chunks.Attach(island, chunk);
}
```

Setting the viewer's radius to zero on Y selects one layer. Set the spawn position's Y separately
to put the island on the water.

`GiveOwnership` chooses whose input drives the ship. `Watch` reads the player set by `Join` and tells
the viewer who receives nearby chunks. To keep edits across unloads, store each island's changed fields
in a simulated dictionary on the streamer under `island.chunkKey` before destroying it. In `Fill`, look up
`chunk.Key` before `Instantiate`, then assign the restored values alongside `chunkKey` before attaching.
To keep the match across launches, [save a checkpoint](saved.md).

## Moving an animal between loaded chunks

`Chunks.Attach` gives the animal a `Visibility` component. Moving its transform leaves that group
unchanged. Keep the destination group's handle on the island you already spawn in each chunk.
Add `public Vector3Int at;`, `public int dimension;` and `public VisibilityGroup group;` to `Island`.
In `Fill`, assign them from `chunk.At`, `chunk.Dimension` and `chunk.Group` alongside `island.chunkKey`.

Give the animal its starting `chunkKey` and `dimension` and attach it at spawn. When its proposed
position crosses a boundary, call this helper from its simulated movement code. This example keeps
the animal in place until the destination island exists.

```csharp unity fragment
// Inside the animal's SimulatedIdentity
void CrossTo(Vector3 next)
{
    if (!TryGetComponent(out Visibility vis)) return;
    var at = Chunks.ChunkAt(next, Chunks.Size);
    foreach (var island in FindAll<Island>())
    {
        if (island.dimension != dimension || island.at != at) continue;
        vis.group = island.group;
        chunkKey = island.chunkKey;
        transform.localPosition = next;
        return;
    }
}
```

Use world coordinates for `next` here and keep the animal unparented. In `Empty`, destroy only
animals whose **current** `chunkKey` matches the unloading chunk. Otherwise unloading the old
island can remove an animal that already crossed. For many islands, index loaded groups by
coordinate and dimension on load and remove those entries on unload.
:::

## What a chunk has

Each grid coordinate is the floor of the world coordinate divided by the chunk size. With 16 m
chunks, chunk (0, 0, 0) covers `[0, 16)` on each axis and has center (8, 8, 8). At X = −0.1 m
you are in column −1. At X = 16 m you are in column 1.

A viewer with a Y radius of zero follows its current layer. If you populate only layer 0,
a player descending to Y = −0.01 m on uneven ground stops seeing it. Give the viewer a Y
radius of 1 to keep layer 0 in range while crossing between layers −1 and 0.

:::unity
| Member | What it is |
|---|---|
| `chunk.At` | Its place on the grid of chunks (`Vector3Int`) |
| `chunk.Center` | Its middle, in the world |
| `chunk.Dimension` | Its dimension |
| `chunk.Key` | Text that names it, to save and load it by |
| `chunk.Group`, `chunk.Audience` | Its visibility group, and the players near it this tick (see [Hiding state from players](visibility.md)) |
| `chunk.Unloading` | Whether it is going |
| `Chunks.ChunkAt(position, Chunks.Size)` | The place on the grid of the chunk a point is in |
:::

:::godot-csharp
| Member | What it is |
|---|---|
| `chunk.At` | Its place on the grid of chunks (`Vector3I`) |
| `chunk.Center` | Its middle, in the world |
| `chunk.Dimension` | Its dimension |
| `chunk.Key` | Text that names it, to save and load it by |
| `chunk.Group`, `chunk.Audience` | Its visibility group, and the players near it this tick (see [Hiding state from players](visibility.md)) |
| `chunk.Unloading` | Whether it is going |
| `Chunks.ChunkAt(position, Chunks.Size)` | The place on the grid of the chunk a point is in |
:::

:::godot
| Member | What it is |
|---|---|
| `chunk.at` | Its place on the grid of chunks (`Vector3i`) |
| `chunk.center` | Its middle, in the world |
| `chunk.dimension` | Its dimension |
| `chunk.key` | Text that names it, to save and load it by |
| `chunk.unloading` | Whether it is going |
| `Chunks.chunk_at(position, Chunks.size)` | The place on the grid of the chunk a point is in |
:::

:::web
| Member | What it is |
|---|---|
| `chunk.at` | Its place on the grid of chunks (`Int3`) |
| `chunk.center` | Its middle, in the world |
| `chunk.dimension` | Its dimension |
| `chunk.key` | Text that names it, to save and load it by |
| `chunk.group`, `chunk.audience` | Its visibility group, and the players near it this tick (see [Hiding state from players](visibility.md)) |
| `chunk.unloading` | Whether it is going |
| `Chunks.chunkAt(position, Chunks.size)` | The place on the grid of the chunk a point is in |
:::

:::unreal
| Member | What it is |
|---|---|
| `Chunk.At` | Its place on the grid of chunks (`FIntVector`) |
| `Chunk.Center()` | Its middle, in the world |
| `Chunk.Dimension` | Its dimension |
| `Chunk.Key()` | Text that names it, to save and load it by |
| `Chunk.Group`, `Chunk.Audience` | Its visibility group, and the players near it this tick (see [Hiding state from players](visibility.md)) |
| `Chunks::ChunkAt(Location)` | The place on the grid of the chunk a point is in |
:::

## Rules

- **A viewer needs its player.** A viewer whose player isn't set keeps nothing loaded.
- **What you put in a chunk is yours to remove.** Putting something in a chunk decides who is sent it; it doesn't
  destroy it when the chunk goes. Destroy it when the chunk is unloading, if it should leave the match too.
- **Dimensions are worlds apart.** A viewer sees only its own dimension's chunks. Change a viewer's dimension to move
  its player to another: the old chunks go after the linger, and the new ones are made and filled.
- **The server holds every loaded chunk**, and each player only those near them. So chunks don't go together with
  host migration (see [When the host leaves](network.md#when-the-host-leaves)).
- **Count nearby chunks locally** for a debug display. If a globally visible streamer changes a total
  whenever a distant player loads or unloads chunks, other players can't predict those changes.
  Their [projection repairs](visibility.md#predicting-without-a-secret) can rise even while they stand still.

:::unity godot-csharp
- `PurrChunkViewer` works on any entity with a place: a plain object, a body or a character controller. Its
  `dimension` moves it between dimensions.
- `Spawn(..., inChunk: chunk)` puts a new entity in a chunk; `Chunks.Attach(entity, chunk)` puts one that already
  exists there.
- A command about something in a chunk runs for the players near it, and for the server
  ([who runs a command](commands.md#who-runs-a-command)). The local and verified events and `View(...)` lambdas it
  causes reach each player who may see them.
:::

:::godot
- `Chunks.set_viewer(node, player, radius, dimension)` makes a node a viewer, or changes it; `Chunks.remove_viewer(node)`
  stops it.
- `Chunks.attach(node, chunk)` puts a node in a chunk: before `add_child` for one you spawn.
:::

:::web
- `Chunks.setViewer(entity, player, radius, dimension)` makes an entity a viewer, or changes it;
  `Chunks.removeViewer(entity)` stops it.
- `spawn({ ..., inChunk: chunk })` puts a new entity in a chunk; `Chunks.attach(entity, chunk)` puts one that already
  exists there.
:::

:::unreal
- `Viewer->Dimension = 1` in simulated code moves its player between dimensions, and `Viewer->Radius` how far they are sent.
- `Chunks::Attach(Actor, Chunk)` puts an Actor in a chunk, on the lines right after its spawn or later.
- A command about something in a chunk runs for the players near it, and for the server
  ([who runs a command](commands.md#who-runs-a-command)).
:::

## Rooms, areas and levels

A match is one world: its scene, and what code spawns into it. What a game calls its rooms or areas are parts of that
world, and an endless world of chunks is only one of them:

| You want | In the match |
|---|---|
| Rooms of a level, a house, an arena split in parts | Parts of the scene. Walls keep bodies apart; collision layers keep one part's bodies from touching another's ([Layers](physics.md#layers)) |
| To know who is in which room | A trigger for each room, and its touches ([Touches](physics.md#touches)) |
| A room players outside it can't see into | A visibility group for what's in it ([Hiding state from players](visibility.md)) |
| A big world, only the parts near players | Chunks, above |
| Worlds apart in one match (an instance per team) | Chunk dimensions: each team's viewers in a dimension of its own |
| Another level | A scene loaded by simulated code ([Restarting, the next level, and scenes beside each other](scene-loads.md)) |

Dimensions decide who is sent what, not what collides: put them apart in space too, or on other collision layers. A
room of [Networking](network.md#rooms-on-purrnets-relay) is a whole match: one room is one match.

:::godot
A trigger is a `SimulatedArea3D` (or `2D`), with `body_entered` and `body_exited`. A viewer's dimension is the fourth
parameter, `Chunks.set_viewer(self, owner_id, Vector3i(2, 1, 2), dimension)`, `0` unless you give one, and
`chunk.dimension` says a chunk's.
:::
