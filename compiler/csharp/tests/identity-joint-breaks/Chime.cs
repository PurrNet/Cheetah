// A chime that rings as its joint breaks, on this machine alone: an [On<T>, Local] OnJointBreak, which runs at this
// machine's frame and changes nothing of the match, only its own [Local] count.

using PurrNet.Cheetah;
using UnityEngine;

public class Chime : SimulatedIdentity
{
    [Local] public int rings;
    [Local] public float loudness;

    [On<Events.JointBroke>, Local]
    void OnJointBreak(float breakForce)
    {
        rings += 1;
        loudness = breakForce;
    }
}
