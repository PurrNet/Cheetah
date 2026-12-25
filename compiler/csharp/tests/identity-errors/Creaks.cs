using PurrNet.Cheetah;
using UnityEngine;

// Unity's OnJointBreak: the simulation sends it to the object a joint is on once it is marked [On<T>], handed the force
// the joint held, as Unity hands it. Unmarked, it is told the mark (Unity never sends it a simulated object), and a
// change it makes to what the simulation keeps is told where it goes; marked and handed something else, or an event,
// it is told what Unity hands it.
public class Creaks : SimulatedIdentity
{
    void OnJointBreak(float breakForce) => Debug.Log(breakForce); // expect: PCS0909
}
