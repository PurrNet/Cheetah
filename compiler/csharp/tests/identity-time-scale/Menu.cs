// A pause menu: each button's method is a command, which a player's click sends and every machine runs at the same
// tick. Its Update shows the scale as the code reads it back.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Menu : SimulatedIdentity
{
    public float shown;
    public int presses;

    [Command]
    public void Pause([Sender] PlayerID sender = default)
    {
        presses += 1;
        Match.timeScale = 0;
    }

    [Command]
    public void Resume([Sender] PlayerID sender = default)
    {
        presses += 1;
        Match.timeScale = 1;
    }

    // A slider's value: worked out as the game runs, so above 1 it is held to 1, and what Unity refuses is refused
    [Command]
    public void Slow(float scale, [Sender] PlayerID sender = default)
    {
        presses += 1;
        Match.timeScale = scale; // expect: PCS0942
    }

    // Halved from what it is
    [Command]
    public void Halve([Sender] PlayerID sender = default)
    {
        presses += 1;
        Match.timeScale *= 0.5f;
    }

    [Simulate]
    void Update() => shown = Match.timeScale;
}
