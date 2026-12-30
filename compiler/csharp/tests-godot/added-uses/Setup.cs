using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// A component the code adds, read, changed and called on the lines after: a class and a struct, on its own node's object,
// on another's and on one just made
[assembly: Settings(title = "AddedUses", tickRate = 60)]

public struct Main : IScene { }

public struct Energy : IComponent
{
    public int Left;
    public void Fill(int by) { Left += by; }
}

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e)
    {
        Spawn(new User { Target = Spawn(new Plain()).GetComponent<Plain>() });
        Spawn(new Plain(), new Shield()); // One made with its class
    }
}
