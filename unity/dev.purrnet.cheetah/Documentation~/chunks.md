<!-- Written by the framework's docs tool from its shared page chunks.md: edit that page and write it again, not this file. -->

# Endless worlds

`Chunks` cuts an endless world into cubes of one size, and keeps only the ones near a player. A **viewer**, on a
player's entity, keeps the chunks around it loaded for that player. A chunk is made when a viewer comes near, and you
fill it. Once nobody has been near it for a while, it goes, and you empty it. Each player is sent only the chunks near
their viewers, with what you put in them.

Put one `WorldStreamer` in the scene. The plain `Spawn` below creates only the components you give it.
An empty `Explorer : SimulatedIdentity` and a `PurrChunkViewer` alone have no position and load **zero**
chunks. Add the simulation's `Builtins.Transform` even at the origin. With the radius below, the viewer
loads 75 chunks (5 x 3 x 5) and `Fill` puts islands in the 25 on layer zero.

Give `Island : SimulatedIdentity` a `public string chunkKey;` field. For a ship with a view, see [Streaming around a player prefab](#streaming-around-a-player-prefab).

```csharp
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

## Streaming around a player prefab

The prefab supplies the transform at the position passed to `Instantiate`. Keep one `WorldStreamer` in the scene. Keep its `Configure` and `Empty` methods above. Replace
`Join` and `Fill` with the fields and methods below. Make two prefabs and drag their root components into
the corresponding fields on the streamer.

1. Put `Ship` and `PurrChunkViewer` on the first root. Set **Radius** to (2, 0, 2) for one horizontal
   layer. Save the script below as `Ship.cs`.
2. Put `Island` on the second root. Give that class a `public string chunkKey;` field so `Empty` can find it.

```csharp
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

```csharp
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

```csharp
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

## What a chunk has

Each grid coordinate is the floor of the world coordinate divided by the chunk size. With 16 m
chunks, chunk (0, 0, 0) covers `[0, 16)` on each axis and has center (8, 8, 8). At X = −0.1 m
you are in column −1. At X = 16 m you are in column 1.

A viewer with a Y radius of zero follows its current layer. If you populate only layer 0,
a player descending to Y = −0.01 m on uneven ground stops seeing it. Give the viewer a Y
radius of 1 to keep layer 0 in range while crossing between layers −1 and 0.

| Member | What it is |
|---|---|
| `chunk.At` | Its place on the grid of chunks (`Vector3Int`) |
| `chunk.Center` | Its middle, in the world |
| `chunk.Dimension` | Its dimension |
| `chunk.Key` | Text that names it, to save and load it by |
| `chunk.Group`, `chunk.Audience` | Its visibility group, and the players near it this tick (see [Hiding state from players](visibility.md)) |
| `chunk.Unloading` | Whether it is going |
| `Chunks.ChunkAt(position, Chunks.Size)` | The place on the grid of the chunk a point is in |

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

- `PurrChunkViewer` works on any entity with a place: a plain object, a body or a character controller. Its
  `dimension` moves it between dimensions.
- `Spawn(..., inChunk: chunk)` puts a new entity in a chunk; `Chunks.Attach(entity, chunk)` puts one that already
  exists there.
- A command about something in a chunk runs for the players near it, and for the server
  ([who runs a command](commands.md#who-runs-a-command)). The local and verified events and `View(...)` lambdas it
  causes reach each player who may see them.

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
