using System;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// What a lever says when it is pulled. Nothing the simulation runs pulls it, so its raise is plain C#, which calls none
// of the methods the simulation subscribed: the port makes `Pull` a command, whose raise is the simulation's.
public partial class Lever : SimulatedIdentity
{
    public event Action<Lever> Pulled;

    [Command]
    public void Pull([Sender] PlayerID sender = default)
    {
        Pulled?.Invoke(this);
    }
}
