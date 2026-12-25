using PurrNet.Cheetah;
using UnityEngine;

// Turns itself off in its third tick: its exit's handler starts
//   if (world.Has<UnityEngine.Inactive>(this) || world.Has<UnityEngine.Inactive>(parted.other)) return;
// as Unity's 3D physics sends no exit for an object going off, and a turn adds Box3D.Off with UnityEngine.Inactive
public class Crate : SimulatedIdentity
{
    public int ticks, enters, exits, leaves;

    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == 3)
            gameObject.SetActive(false);
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) => enters += 1;

    [On<Events.Parted>]
    void OnCollisionExit(Collision collision) => exits += 1;

    // A trigger's exit is dropped the same way
    [On<Events.Parted>]
    void OnTriggerExit(Collider other) => leaves += 1;
}
