// Objects with colliders moved by their Transforms, as Unity's follow them: a stick poked out by a plain helper method
// (a child of a PurrRigidbody's object, and of a PurrCharacterController's), a door turned by the script on its own
// object, and a PurrRigidbody's object put elsewhere. Rays from the script say where each collider is. On the fifth tick
// the stick goes out and the door opens, on the tenth both go back, on the fifteenth the body's object is moved.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Colliders moved by their objects, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public class Poker : SimulatedIdentity
{
    public GameObject stickObject;
    public Vector3 pokePosition;
    public bool pokeCheck;
    public int ticks;
    public bool home, poked; // Whether a ray meets the stick where it was, and where it is poked to

    [Simulate]
    void Control()
    {
        ticks += 1;
        if (ticks == 5 || ticks == 10)
        {
            pokeCheck = !pokeCheck;
            ApplyPoke();
        }
        if (ticks == 15 && TryGetComponent(out PurrRigidbody _)) transform.position += Vector3.right * 20; // expect: PCS0901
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

    static bool Meets(Vector3 at) => Physics.Raycast(at + Vector3.up * 5, Vector3.down, 10f);
}
