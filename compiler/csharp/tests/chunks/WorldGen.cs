using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ChunksTest", tickRate = 60)]

public struct Main : IScene { }

public struct Tree : IComponent
{
    public Vector3 At;
    public string ChunkKey;
}

public class WorldGen : SimulatedIdentity
{
    public int LoadedCount;
    public int UnloadedCount;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Chunks.Size = 16f;
        Chunks.Linger = 5;
        Spawn(new WorldGen());
    }

    [On<Events.PlayerJoined>]
    static void OnJoin(Events.PlayerJoined e)
    {
        Spawn(new PurrNet.Cheetah.Builtins.Transform(), new PurrChunkViewer { player = e.player, dimension = 0, radius = new Vector3Int(1, 0, 1) });
    }

    [Simulate] static void MoveViewer(PurrChunkViewer viewer) => viewer.dimension += 1;

    [On<Chunks.Loading>]
    void Fill(Chunk chunk)
    {
        LoadedCount += 1;
        Spawn(new Tree { At = chunk.Center, ChunkKey = chunk.Key }, inChunk: chunk);
    }

    [On<Chunks.Unloading>]
    void Save(Chunk chunk)
    {
        UnloadedCount += 1;
    }
}
