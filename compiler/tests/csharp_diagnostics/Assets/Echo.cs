using PurrNet.Cheetah;

public struct Ring : IEvent { public int loud; }

public struct Wall : IComponent { public int shakes; }

public static class Echo
{
    // Two handlers of one event with the same components: C# takes them as overloads, by what is handed or not
    [On<Ring>]
    static void Heard(Ring ring, ref Wall wall) => wall.shakes += ring.loud;

    [On<Ring>]
    static void Heard(ref Wall wall) => wall.shakes += 1;

    // Two handlers of one name, so `[After]` of it doesn't say which
    [On<Ring>]
    static void Rung(ref Wall wall) => wall.shakes += 2;

    [On<Ring>]
    static void Rung(Ring ring) { }

    [On<Ring>, After(nameof(Rung))]
    static void Last(ref Wall wall) => wall.shakes = 0;
}
