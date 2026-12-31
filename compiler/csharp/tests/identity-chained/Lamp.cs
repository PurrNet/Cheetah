// `a = b = v;` where a place is more than a field of the class's own: a body's velocities and settings, scripts turned
// off, a transform's place and parent, tags, the match's time scale, another entity's fields, a property with a `set`
// of its own. Each is the line it would be alone, the last first, and a value a property is given is worked out once.

using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

[RequireComponent(typeof(PurrRigidbody))]
public class Lamp : SimulatedIdentity
{
    public Lamp next, last;
    public int turns, half;
    public float scale;
    PurrRigidbody rb;

    public int Half { get => half; set => half = value / 2; }

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
    }

    int Turn()
    {
        turns++;
        return turns;
    }

    [Simulate]
    void Bodies()
    {
        rb.linearVelocity = rb.angularVelocity = Vector3.zero;
        rb.linearVelocity = rb.angularVelocity = new Vector3(Turn(), 0, 0);
        rb.useGravity = rb.isKinematic = turns > 3;
    }

    [Simulate]
    void Others()
    {
        next.turns = last.turns = turns; // expect: PCS0906 PCS0938 PCS0906 PCS0938
        next = last = this;
        next.enabled = last.enabled = false;
        tag = next.tag = "Player";
        transform.position = transform.localScale = Vector3.one * scale;
        scale = Match.timeScale = 0.5f;
    }

    int Handed()
    {
        next = last;
        return Turn();
    }

    // Whose `turns` it is, C# finds before Handed() makes `next` another
    [Simulate]
    void Handing()
    {
        next.turns = half = Handed(); // expect: PCS0906 PCS0938
        next.next.turns += half = Handed(); // expect: PCS0902 PCS0906 PCS0938
        (half > 2 ? next : last).turns = half = Handed(); // expect: PCS0906 PCS0938
        next.turns = half = 0;
    }

    // `Half` keeps half of what it is given, and `turns` is given all of it, as in C#
    [Simulate]
    void Halves() => turns = Half = Turn() * 2;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Match.Spawn(new Lamp { scale = 1 }, new PurrNet.Cheetah.Builtins.Transform(), new PurrNet.Cheetah.Game.Box3D.Body());
    }
}
