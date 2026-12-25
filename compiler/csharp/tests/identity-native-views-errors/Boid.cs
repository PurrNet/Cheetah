// What [Native] refuses: the mark on anything but a [View] (PCS0009); Unity's
// objects in a native view (PCS0510), which says to move the line to a plain [View]; and in a class's own, whose
// objects go at once, another object's [Local] field changed, or one holding a list (PCS0553), each said in C#; and a class taken as the
// server confirmed it, which a row holds (PCS0553).
using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;

public class Boid : SimulatedIdentity
{
    public float speed;
    public Animator animator;
    public Boid leader;
    [Local] public float age;
    [Local] public List<int> trail = new List<int>();

    [View, Native] void Animate() { animator.SetFloat("speed", speed); }   // expect: PCS0510
    [View, Native] void Lead() { if (leader != null) leader.age = 1; }     // expect: PCS0553
    [View, Native] void Trace() { trail.Add(1); }                          // expect: PCS0553
    [View, Native] static void Two(Boid now, [Verified] Boid sure) => Debug.Log($"{now.speed} {sure.speed}"); // expect: PCS0553
    [Simulate, Native] void Tick() { }                                     // expect: PCS0009
    [Native] void Nothing() { }                                            // expect: PCS0009
}
