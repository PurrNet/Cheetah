// What one line does, in C#'s order and once: whose field or function it is, what it's found by, what it's given and what
// `+=` adds to, each before the call after it that changes it.

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Main : IScene { }

public struct Pair
{
    public int a, b;

    public Pair(int a, int b)
    {
        this.a = a;
        this.b = b;
    }

    public readonly int Sum(int more) => a + b + more;

    public static Pair operator +(Pair x, Pair y) => new Pair(x.a + y.a, x.b + y.b);
}

public class Gate : SimulatedIdentity
{
    public int shots, age, last;
    public Gate other;
    public Pair pair;
    public List<int> list = new List<int> { 5, 6, 7 };

    public int? Best { get; set; }

    int Bump(int by)
    {
        shots = shots * 10 + by;
        return by;
    }

    bool Is(int size) => shots == size;

    Gate Pick(int by)
    {
        Bump(by);
        return this;
    }

    Gate Found(int by)
    {
        Bump(by);
        return other;
    }

    int Raise(int by)
    {
        age += by;
        return age;
    }

    [Simulate]
    void Several()
    {
        Pick(1).age = last = Bump(2); // expect: PCS0906 PCS0904
        shots += last = Bump(3);
        Pick(1).age += list[0] = Bump(2); // expect: PCS0906 PCS0904
        list[^Bump(1)] = last = Bump(2);
        list[list[0] % 3] = last = Bump(2);
    }

    [Simulate]
    void Either()
    {
        if ((age > 1 ? this : other).Is(3)) // expect: PCS0902 PCS0938
            last = 1;
        last = (Is(1) ? Pick(2) : other).Raise(Bump(3)); // expect: PCS0906 PCS0938 PCS0904
        pair = pair + default(Pair);
    }

    [Simulate]
    void Asked()
    {
        if (Found(1)?.Raise(Bump(2)) == null) // expect: PCS0906
            last = 1;
        if (Found(1)?.Best == null) // expect: PCS0902
            last = 2;
        last = Found(1)?.Best ?? Bump(2); // expect: PCS0902
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Gate());
}
