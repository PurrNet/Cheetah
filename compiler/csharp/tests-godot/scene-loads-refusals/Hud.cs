using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "SceneLoadsRefusals", tickRate = 60)]

public struct Main : IScene { }

public struct Restarted : IEvent { }

// Scene changes the match can't make: from this machine's own code, to what isn't a scene, and read for its Error;
// the scene read as this machine holds it
public partial class Hud : SimulatedIdentity
{
    public int Score;

    [View]
    void Show()
    {
        if (Score > 3) GetTree().ReloadCurrentScene(); // expect: PGC0009
    }

    [On<Restarted>, Local]
    void Heard(Restarted r)
    {
        GetTree().ChangeSceneToFile("res://main.tscn"); // expect: PGC0009
    }

    [Simulate]
    void Tick()
    {
        Score++;
        GetTree().ChangeSceneToFile("res://level_2.gd"); // expect: PGC0009
        var started = GetTree().ReloadCurrentScene(); // expect: PGC0009
        View(() => GetTree().ReloadCurrentScene()); // expect: PGC0009
        var scene = GetTree().CurrentScene; // expect: PGC0009
        Score = GetTree().CurrentScene.GetChildCount(); // expect: PGC0009
        var owner = GetTree().CurrentScene.Owner; // expect: PGC0009
        var window = GetTree().Root; // expect: PCS0548
        Score = scene.GetChildCount() + window.GetChildCount(); // expect: PCS0542
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new Hud());
}
