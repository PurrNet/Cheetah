using PurrNet.Cheetah;
using UnityEngine;

// Counts the joints of its object that broke
public class BreakListener : SimulatedIdentity
{
    public int breaks;

    [On<Events.JointBroke>]
    void OnJointBroke() { breaks++; }
}
