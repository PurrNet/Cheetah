// The frame's view passes: native and plain views alternate
// within a frame as their [After]s and [Before]s say, the fewest passes that holds them. A native view after a plain
// one is a native pass Unity's runner asks for (`[Embed(1)]`); a plain view after that one is the plain pass after it
// (the facts' `pass`), and a plain view's place among its pass's is the plain views it comes after (`after`).
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public class Scout : SimulatedIdentity
{
    public float speed = 1;
    public Transform model;
    [Local] public float gathered;
    [Local] public float hitPoint;
    [Local] public float planned;

    [Simulate] void Run() => speed += 0.1f;

    [View, Native] void Gather() => gathered += speed;                                // the frame's own native views
    [View, Native, After(nameof(Gather))] void Tidy() => gathered *= 0.5f;           // ...after Gather, in the same pass

    [View, Before(nameof(ReadPhysics))] void Aim() => model.forward = Vector3.up;    // plain pass 0, first
    [View] public void ReadPhysics() => hitPoint = model.position.y;                 // ...then this, which writes a [Local]
    [View, Native, After(nameof(ReadPhysics)), After(nameof(Tidy))] void Plan() => planned = hitPoint + gathered; // native pass 1
    [View, After(nameof(Plan))] public void Show() => model.localScale = Vector3.one * planned;  // plain pass 1

    [View, Native, After(nameof(Show))]                                              // native pass 2, over every scout
    static void Settle()
    {
        foreach (var scout in FindAll<Scout>())
            scout.planned = 0;
    }
}

public static class Tally
{
    [View, After(nameof(Scout.Show))] static void Count(Scout scout) => Debug.Log(scout.planned);   // plain pass 1, after Show
    [View, After(typeof(Scout))] static void Last(Scout scout) { }                                   // after every Scout view: plain pass 2
}
