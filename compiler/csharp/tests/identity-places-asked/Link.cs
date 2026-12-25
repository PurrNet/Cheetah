using PurrNet.Cheetah;
using UnityEngine;

// Whether a write of `transform.position` costs a method its threads is decided by the whole game, which purrc knows:
// the hint PCS0900 is held to purrc's schedule (threads.expected), and said only where the schedule's own reason for
// the method is that write.
//
// One link of a chain hangs under another. A link's place in the world reads the link above it, which the same method
// writes for that one, so `Drift` runs for one link at a time: the hint is said.
public class Link : SimulatedIdentity
{
    public Link above;
    public Vector3 push;

    [Simulate]
    void Hang()
    {
        if (above != null && transform.parent == null) transform.SetParent(above.transform);
    }

    [Simulate]
    void Drift() => transform.position += push; // expect: PCS0900

    // The same write in a function `Sway` calls: the hint is about `Sway`, which the schedule names
    [Simulate]
    void Sway() => Nudge(push * 0.5f);

    void Nudge(Vector3 by)
    {
        transform.position += by; // expect: PCS0900
    }

    // A direction in the world's space reads what is above the link too, which `Turn` changes for the link above:
    // the hint for that read is PCS0908, held to the schedule the same way, and said here
    [Simulate]
    void Turn() => transform.localPosition += transform.forward * Match.deltaTime; // expect: PCS0908
}
