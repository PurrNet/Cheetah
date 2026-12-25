// A closed hierarchy kept as one value (Lowerer.Values.Hierarchy.cs): what only an object can say of it, what the
// Inspector would fill, and a hierarchy that is no value.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public interface IStep
{
    int Size();
}

[System.Serializable]
public class Walk : IStep
{
    public int length;

    public int Size() => length;
}

public class Jump : IStep
{
    public int height;

    public Jump(int height)
    {
        this.height = height;
    }

    public int Size() => height * 2;
}

public class Hop : IStep
{
    public int Size() => 1;
}

// A property each class answers its own way: no value
public abstract class Shape
{
    public abstract int Area { get; }
}

public class Square : Shape
{
    public int side;

    public override int Area => side * side;
}

public class Circle : Shape
{
    public int radius;

    public override int Area => radius * radius * 3;
}

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Route());
}
