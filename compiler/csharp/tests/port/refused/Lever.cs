using System;
using UnityEngine;

// What a lever says when it is pulled. Nothing the simulation runs pulls it, so its raise is plain C#, which calls none
// of the methods the simulation subscribed: the port makes `Pull` a command, whose raise is the simulation's.
public class Lever : MonoBehaviour
{
    public event Action<Lever> Pulled;

    public void Pull()
    {
        Pulled?.Invoke(this);
    }
}
