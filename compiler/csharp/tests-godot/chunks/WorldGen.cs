using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "GodotChunksTest", tickRate = 60)]

public struct Main : IScene { }

public struct Tree : IComponent
{
    public Vector3 At;
    public string ChunkKey;
}

public partial class WorldGen : SimulatedIdentity
{
    [Export] public PackedScene IslandScene;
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
        Spawn(new PurrNet.Cheetah.Builtins.Transform(), new PurrChunkViewer { Player = e.Player, Dimension = 0, Radius = new Vector3I(1, 0, 1) });
    }

    [On<Chunks.Loading>]
    void Fill(Chunk chunk)
    {
        LoadedCount += 1;
        Spawn(new Tree { At = chunk.Center, ChunkKey = chunk.Key }, inChunk: chunk);
        var island = IslandScene.Instantiate<ChunkIsland>();
        island.Position = chunk.Center;
        island.ChunkKey = chunk.Key;
        Chunks.Attach(island, chunk);
        AddChild(island);
        var island2 = IslandScene.Instantiate<ChunkIsland>();
        island2.Position = chunk.Center;
        AddChild(island2);
        Chunks.Attach(island2, chunk);
    }

    [On<Chunks.Unloading>]
    void Save(Chunk chunk)
    {
        UnloadedCount += 1;
    }
}
