using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "SceneLoads", tickRate = 60)]

public struct Main : IScene { }

// Godot's scene changes in simulated C#: the scene again, the next one by its path, one
// worked out as the game runs, a PackedScene set in the Inspector and one loaded by its path, each the match's; a
// player who joins the new scene again is heard by its nodes alone
public partial class Arena : SimulatedIdentity
{
    [Export] public PackedScene NextLevel;
    public int Joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined joined) => Joined++;

    [Command]
    public void Restart([Sender] PlayerID sender = default) => GetTree().ReloadCurrentScene();

    [Command]
    public void Next([Sender] PlayerID sender = default)
    {
        GetTree().ChangeSceneToFile("res://level_2.tscn");
    }

    [Command]
    public void Go(string path, [Sender] PlayerID sender = default)
    {
        GetTree().ChangeSceneToFile(path);
    }

    [Command]
    public void GoPacked([Sender] PlayerID sender = default)
    {
        GetTree().ChangeSceneToPacked(NextLevel);
    }

    [Command]
    public void Home([Sender] PlayerID sender = default)
    {
        GetTree().ChangeSceneToPacked(GD.Load<PackedScene>("res://main.tscn"));
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new Arena());
}
