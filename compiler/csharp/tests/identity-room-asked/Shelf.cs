using System.Collections.Generic;
using PurrNet.Cheetah;

// How much room a list is asked to have is nothing to the match, but what working it out changes is done
public class Shelf : SimulatedIdentity
{
    public List<int> books;
    public int asked;

    [Simulate]
    void Fill()
    {
        books.EnsureCapacity(16);
        books.EnsureCapacity(books.Count + 4);
        books.EnsureCapacity(Next());
        books.EnsureCapacity(asked++);
        books.Capacity = Next();
        books.EnsureCapacity(Next() + 1);
        books.TrimExcess();
        if (asked > 9) books.EnsureCapacity(Next());
        if (asked > 99) books.TrimExcess();
    }

    int Next() => ++asked;
}

public struct Main : IScene { }

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned spawned) => Match.Spawn(new Shelf());
}
