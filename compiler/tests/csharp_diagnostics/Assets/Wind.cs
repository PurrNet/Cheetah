using PurrNet.Cheetah;

public struct Leaf : IComponent
{
    public float drift;
}

public static class Wind
{
    // A static class's, and one of a class in it: each named by its class, as the C# has it
    [Simulate]
    static void Blow(ref Leaf leaf) => leaf.drift += 1;

    public static class Gusts
    {
        [Simulate]
        static void Blow(ref Leaf leaf) => leaf.drift += 5;
    }
}
