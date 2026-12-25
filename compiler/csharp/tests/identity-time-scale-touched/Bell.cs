// A handler of what the physics step sends is on the fixed step's side whatever it is named, in a game whose code
// sets the match's time scale (Lowerer.Identity.TimeScale, OnFixedSide): its `Match.deltaTime` is the step's length,
// as Unity's is in OnCollisionEnter. The bell hears the touch by Unity's name, the gong (Gong.cs) under a name of its
// own and the chime (Chime.cs) under another: the three read `Match.deltaTime` alike.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Bell : SimulatedIdentity
{
    public float rung;

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        rung += Match.deltaTime;
    }
}
