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

// Data in no hierarchy: Unity saves its fields, but for one saved as the class it holds
[System.Serializable]
public class Leg
{
    public int length;
}

[System.Serializable]
public class Trip
{
    public int cost;
    [UnityEngine.SerializeReference] public IStep first; // expect: PCS0570
}

// A class with another under it, which Unity saves by its own fields; and a struct that holds one
[System.Serializable]
public class Toll
{
    public int cost;
}

[System.Serializable]
public class NightToll : Toll
{
    public int extra;
}

[System.Serializable]
public struct Gate
{
    public int width;
    public NightToll toll; // expect: PCS0570
}

// An asset: what no row holds is said where the simulation reads it, and only there
public class Sign : UnityEngine.ScriptableObject
{
    public int cost;
    [UnityEngine.SerializeReference] public IStep step;
    public Walk walk;
    public Toll toll;
    [UnityEngine.SerializeReference] public Leg leg;
    [UnityEngine.SerializeReference] public IStep unread;
    [UnityEngine.SerializeReference] System.Collections.Generic.List<IStep> steps = new System.Collections.Generic.List<IStep>();

    public int Steps() => steps.Count; // expect: PCS0566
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
