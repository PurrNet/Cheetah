// A walker whose own class only says which it is: its CharacterController is moved and set by the Commander's code
// (Commander.cs).

using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public int lane;

    public CharacterController Controller => GetComponent<CharacterController>();
}
