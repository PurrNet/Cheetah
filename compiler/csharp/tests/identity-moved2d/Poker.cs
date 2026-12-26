// identity-moved in 2D: a stick under a PurrRigidbody2D's object poked out by a plain helper method, a door turned by
// the script on its own object, and the body's object put elsewhere, each asked for by a point.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Colliders moved by their objects in 2D, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public class Poker : SimulatedIdentity
{
    public GameObject stickObject;
    public Vector3 pokePosition;
    public bool pokeCheck;
    public int ticks;
    public bool home, poked; // Whether the stick is where it was, and where it is poked to

    [Simulate]
    void Control()
    {
        ticks += 1;
        if (ticks == 5 || ticks == 10)
        {
            pokeCheck = !pokeCheck;
            ApplyPoke();
        }
        if (ticks == 15 && TryGetComponent(out PurrRigidbody2D _)) transform.position += Vector3.right * 20; // expect: PCS0901
    }

    void ApplyPoke()
    {
        if (pokeCheck) // expect: PCS0903
            stickObject.transform.localPosition = pokePosition; // expect: PCS0938
        else
            stickObject.transform.localPosition = Vector3.zero;
    }

    [Simulate, After(nameof(Control))]
    void Look()
    {
        home = Meets(transform.position);
        poked = Meets(transform.position + pokePosition);
    }

    static bool Meets(Vector3 at) => Physics2D.OverlapPoint(at) != null;
}
