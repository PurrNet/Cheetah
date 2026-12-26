// Which objects the simulated code moves, as the facts say it to the build, which has a part's collider and scenery
// follow where one is (Lowerer.Unity.Physics.Moved.cs): "movesTransform" and "scalesTransform" for a class's own objects,
// "movesUnder" for what is under them, "movesHeld" and "scalesHeld" for what the Inspector sets a field to. Every object
// moved here is known by one of these, through the locals, parameters, lists and methods it is handed on by, so the
// assembly has no "movesFound" (identity-moved-any has).

using PurrNet.Cheetah;
using UnityEngine;

// Its blade is the Inspector's, handed on to a method that moves it
public class Player : SimulatedIdentity
{
    public Transform blade;
    public int swings;

    [Simulate]
    void Swing()
    {
        swings++;
        Place(blade, new Vector3(0, 0, swings));
    }

    void Place(Transform what, Vector3 where)
    {
        what.localPosition = where; // expect: PCS0903 PCS0938
    }
}
