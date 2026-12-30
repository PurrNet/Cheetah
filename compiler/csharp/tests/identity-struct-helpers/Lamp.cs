using PurrNet.Cheetah;
using UnityEngine;

public class Lamp : SimulatedIdentity, ILook
{
    public bool Look() => Physics.Raycast(transform.position, Vector3.forward, 5f);
}
