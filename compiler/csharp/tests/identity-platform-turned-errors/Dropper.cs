// Each refusal of a PlatformEffector2D in the simulation's code once: a member it has none of, a turn inside an
// expression, and Effector2D asked. And what isn't refused: another object's, through a GameObject it keeps and through a
// field the Inspector gives, and each kind of member set and read.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "A PlatformEffector2D refused", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public class Dropper : SimulatedIdentity
{
    public GameObject other;
    public PlatformEffector2D given;
    public PlatformEffector2D maybe;
    PlatformEffector2D own;
    public float arc;
    public bool on;

    void Awake()
    {
        own = GetComponent<PlatformEffector2D>();
    }

    void Start()
    {
        if (maybe == null)
            maybe = GetComponent<PlatformEffector2D>(); // expect: PCS0506
    }

    [Simulate]
    void Tick()
    {
        other.GetComponent<PlatformEffector2D>().rotationalOffset = 180;
        given.rotationalOffset = 180;
        maybe.rotationalOffset = 0;
        own.surfaceArc = 90;
        arc = own.sideArc;
        own.enabled = false;
        own.colliderMask |= 1 << 3;
        own.hideFlags = HideFlags.None; // expect: PCS0533
        arc = (own.rotationalOffset = 90) + 1; // expect: PCS0533
        if (TryGetComponent(out PlatformEffector2D found))
            on = true;
        on = GetComponent<Effector2D>() != null; // expect: PCS0510
    }
}
