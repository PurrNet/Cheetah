using PurrNet.Cheetah;
using UnityEngine;

// An unmarked `Update` that changes what the simulation owns, in a game with a simulated `LateUpdate`: told the mark,
// under Unity's name
public class Drifter : SimulatedIdentity
{
    public float x;

    void Update()
    {
        x += Time.deltaTime; // expect: PCS0506
    }
}
