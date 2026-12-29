// The PurrRigidbody2D of an object this tick made, kept: the object itself, which has the body once the tick ends
// (identity-made-bodies runs the 3D one). After a wait, and where another object may have been given to the name since,
// the object is there to be asked, as any other's is.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Faceoff2D());
}

public class Faceoff2D : SimulatedIdentity
{
    public GameObject puckPrefab;
    public Faceoff2D rival;
    public PurrRigidbody2D puck, second, late, either;
    public int ticks;

    [Simulate]
    void Run()
    {
        ticks++;
        if (ticks != 1)
            return;
        var spawned = Instantiate(puckPrefab);
        puck = spawned.GetComponent<PurrRigidbody2D>();
        second = Instantiate(puckPrefab).GetComponent<PurrRigidbody2D>();
        StartCoroutine(Late()); // expect: PCS0915
    }

    IEnumerator Late()
    {
        var spawned = Instantiate(puckPrefab);
        yield return null;
        late = spawned.GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void Either()
    {
        if (ticks != 2)
            return;
        var spawned = Instantiate(puckPrefab);
        if (rival != null) // expect: PCS0902
            spawned = rival.gameObject;
        either = spawned.GetComponent<PurrRigidbody2D>();
    }
}
