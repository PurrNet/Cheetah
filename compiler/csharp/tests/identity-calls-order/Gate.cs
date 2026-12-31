// What one line does, in C#'s order and once: whose field or function it is, what it's found by, what it's given and what
// `+=` adds to, each before the call after it that changes it.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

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
    public Vector3 way;
    public Quaternion turn;
    public Color tint;
    public List<int> list = new List<int> { 5, 6, 7 };
    public Dictionary<int, int> map = new Dictionary<int, int>();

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

    Vector3 Place(int by) => new Vector3(Bump(by), 0, 0);

    // What Unity's own members are asked of and given, however often and in whatever order Purr's name it
    [Simulate]
    void Engine()
    {
        way = Pick(1).transform.forward; // expect: PCS0902
        transform.localPosition = way;
        turn = Quaternion.AngleAxis(Bump(1), Place(2));
        if (age > 1 && Pick(1).transform.forward.y > 0) // expect: PCS0902
            last = 1;
        if (age > 1 && Color.Lerp(tint, new Color(Bump(1), 0, 0), Bump(2)).r > 0)
            last = 2;
        Pick(1).transform.Translate(Place(2), Pick(3).transform); // expect: PCS0902 PCS0903
        Pick(1).other.transform.Translate(Place(2)); // expect: PCS0902 PCS0938 PCS0903
        Pick(1).transform.Translate(Place(2)); // expect: PCS0903
        Pick(1).transform.SetPositionAndRotation(Place(2), Quaternion.AngleAxis(Bump(3), Vector3.up)); // expect: PCS0903
    }

    // What is given for where there is none, or beside two that differ, is worked out all the same. A place that is changed,
    // or that has a list in it, stays the place
    [Simulate]
    void Given()
    {
        last = map.GetValueOrDefault(shots, Bump(1));
        last = Pick(1).map.GetValueOrDefault(Bump(2), Bump(3)); // expect: PCS0902
        if (age > 1 && map.GetValueOrDefault(shots, Bump(1)) > 1)
            last = 2;
        last = Best.GetValueOrDefault(Bump(4));
        map.TryAdd(Bump(1), Bump(2));
        if ((shots, Bump(1)) == (last, Bump(2)))
            last = 3;
        way.Set(Bump(1), way.x, 2);
        list.Insert(list[^(Bump(1) % 3 + 1)] % 3, shots);
    }

    // A line that leaves what the engine's member gives still does what it's given
    [Simulate]
    void Leaves()
    {
        Mathf.Max(Bump(1), 3);
        list.Contains(Bump(2));
        "123".IndexOf(age + Bump(3).ToString());
        transform.TransformPoint(Place(4));
        Random.Range(0, 5);
        Pick(5).GetComponent<Gate>();
        new Vector3(Bump(6), 2, 3).Normalize();
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Gate(), new Guards());
}
