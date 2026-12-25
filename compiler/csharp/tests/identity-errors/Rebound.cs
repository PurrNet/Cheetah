using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// What is refused of a key set in the Inspector, each
// once. A `KeyCode` field the code reads as a key can be the keys it is given by name; what lowers is in
// ../identity-keys.
public class Rebound : SimulatedIdentity
{
    public KeyCode useKey = KeyCode.E;
    public KeyCode f13Key = KeyCode.F13; // expect: PCS0510
    public KeyCode kept = KeyCode.F13;
    public Rebound other;
    public int n;

    [Simulate, With<Owner>]
    void Read()
    {
        if (Input.GetKeyDown(useKey)) n++;
        if (Input.GetKey(f13Key)) n++;
        KeyCode picked = useKey;
        if (Input.GetKey(picked)) n++; // expect: PCS0510
        if (kept == KeyCode.F13) n++;
    }

    // A key chosen while the game runs, given to a field the code reads as a key
    [Command]
    void Rebind(KeyCode key, [Sender] PlayerID sender = default)
    {
        useKey = key; // expect: PCS0510
    }

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        useKey = other.useKey; // expect: PCS0510
        useKey = n > 0 ? KeyCode.F : (KeyCode)n; // expect: PCS0510
        useKey++; // expect: PCS0510
        useKey = KeyCode.ScrollLock; // expect: PCS0510
        // ...and to one it doesn't read as a key, which is a number like any other
        kept = (KeyCode)n;
    }
}
