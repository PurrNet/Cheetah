<!-- Written by the framework's docs tool from its shared page chunks.md: edit that page and write it again, not this file. -->

# Endless worlds

`Chunks` cuts an endless world into cubes of one size, and keeps only the ones near a player. A **viewer**, on a
player's entity, keeps the chunks around it loaded for that player. A chunk is made when a viewer comes near, and you
fill it. Once nobody has been near it for a while, it goes, and you empty it. Each player is sent only the chunks near
their viewers, with what you put in them.

```ts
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

The player's own entity is the viewer, for its owner:

```ts
import { Chunks, Events, Int3, on, Simulated } from "@purrnet/cheetah";

export class Explorer extends Simulated {
    @on(Events.EarlySpawned)
    watch() {
        // Two chunks to each side, one up and down, kept loaded around this entity
        Chunks.setViewer(this, this.owner, new Int3(2, 1, 2));
    }
}
```

## What a chunk has

Each grid coordinate is the floor of the world coordinate divided by the chunk size. With 16 m
chunks, chunk (0, 0, 0) covers `[0, 16)` on each axis and has center (8, 8, 8). At X = −0.1 m
you are in column −1. At X = 16 m you are in column 1.

A viewer with a Y radius of zero follows its current layer. If you populate only layer 0,
a player descending to Y = −0.01 m on uneven ground stops seeing it. Give the viewer a Y
radius of 1 to keep layer 0 in range while crossing between layers −1 and 0.

| Member | What it is |
|---|---|
| `chunk.at` | Its place on the grid of chunks (`Int3`) |
| `chunk.center` | Its middle, in the world |
| `chunk.dimension` | Its dimension |
| `chunk.key` | Text that names it, to save and load it by |
| `chunk.group`, `chunk.audience` | Its visibility group, and the players near it this tick (see [Hiding state from players](visibility.md)) |
| `chunk.unloading` | Whether it is going |
| `Chunks.chunkAt(position, Chunks.size)` | The place on the grid of the chunk a point is in |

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

- `Chunks.setViewer(entity, player, radius, dimension)` makes an entity a viewer, or changes it;
  `Chunks.removeViewer(entity)` stops it.
- `spawn({ ..., inChunk: chunk })` puts a new entity in a chunk; `Chunks.attach(entity, chunk)` puts one that already
  exists there.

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
