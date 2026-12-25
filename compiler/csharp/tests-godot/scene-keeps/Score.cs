using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "SceneKeeps", tickRate = 60)]

public struct Main : IScene { }

// Keeping a node when the scene changes, and reading which scene the match has: the node
// keeps itself with Godot's own move and the next scene's copy frees itself; a tick and a helper it calls read the
// scene's path and name; a wait a join handler starts is the node's, so it ends with the node and its scene
public partial class Score : SimulatedIdentity
{
    public int Points;
    public bool Kept;
    public int ArenaTicks;
    public string LastScene = "";
    public string ScenePath = "";

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned e)
    {
        foreach (var other in FindAll<Score>())
        {
            if (other != this && other.Kept)
            {
                QueueFree(); // The next scene's copy: the kept one is there
                return;
            }
        }
        Kept = true;
        Reparent(GetTree().Root);
    }

    [Simulate]
    void Tick()
    {
        if (GetTree().CurrentScene.SceneFilePath == "res://main.tscn")
            ArenaTicks++;
        LastScene = SceneName();
        ScenePath = GetTree().CurrentScene.SceneFilePath; // set straight from the match's scene
    }

    string SceneName() => GetTree().CurrentScene.Name;

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined joined)
    {
        Celebrate();
        Wave();
    }

    async PurrTask Celebrate()
    {
        await Wait.Seconds(2f);
        Points++;
    }

    // Reads nothing of its node, and is still the node's: handed its component, it ends with it
    async PurrTask Wave()
    {
        await Wait.Seconds(1f);
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e) => Spawn(new Score());
}
