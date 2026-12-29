// A game whose lines the lowering loses once it's broken on purpose (run.mjs), which the comments name
using PurrNet.Cheetah;
using UnityEngine;

public class Gate : SimulatedIdentity
{
    public int open;
    public int shots;
    public float speed;

    [Simulate]
    void Tick()
    {
        int left = 3;
        while (left > 0) // lost: early
        {
            left -= 1; // lost: early
        }
        if (open > 2)
        {
            open = 0; // lost: skips
            shots = 1;
        }
        else
        {
            open += 1; // lost: half
        }
        Fire(2); // lost: refused
        shots = (int)speed; // wrong: gives_up
        speed = Mathf.Abs(speed); // wrong: misnames
    }

    void Fire(int by)
    {
        shots += by;
    }
}

public struct Main : IScene { }
