// What a call through an interface of simulated classes refuses, each once, with what to write instead

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Interface errors", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public interface IHurt
{
    void Hurt(int n, Tree by);
    int Hp { get; set; }
}

// A body in the interface, which a class doesn't give
public interface IDefault
{
    void Run();
    void Twice() { Run(); Run(); }
}

public interface IExplicit { void Go(); }

public interface IAgain { void Again(); }

public interface IGeneric { void Take<T>(T value); }

public interface IReach { void Reach(); }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // Two classes that implement IHurt on one entity
        Spawn(new Rock(), new Tree()); // expect: PCS0505
        Spawn(new User());
    }
}
