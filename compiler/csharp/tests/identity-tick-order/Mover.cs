// Methods that change their body, ordered against other methods: each is still before the physics step, as a
// FixedUpdate is before Unity's physics, so what it sets is in its own tick's step (PlacedOffTheStep). Nudge is after
// Player's methods and Brake before Player.Move, and both before the step. Settle is after CameraRig.PostStep, which is
// after the step, so it is too: before the step as well would be a loop. Last, after every other [Simulate] method
// (Stages.Tick), is after PostStep with them, so after the step too. Steady says nothing of its own, but
// CameraRig.Watch, after the step, says it is before Steady: so Steady is after the step as well.

using PurrNet.Cheetah;
using UnityEngine;

public class Mover : SimulatedIdentity
{
    [Simulate, After<Player>]
    void Nudge() => GetComponent<PurrRigidbody>().linearVelocity = new Vector3(1, 0, 0);

    [Simulate, Before(nameof(Player.Move))]
    void Brake() => GetComponent<PurrRigidbody>().linearVelocity = Vector3.zero;

    [Simulate, After(nameof(CameraRig.PostStep))]
    void Settle() => GetComponent<PurrRigidbody>().angularVelocity = Vector3.zero;

    [Simulate]
    public void Steady() => GetComponent<PurrRigidbody>().angularVelocity = new Vector3(0, 0, 1);

    [Simulate, After(Stages.Tick)]
    void Last() => GetComponent<PurrRigidbody>().linearVelocity = new Vector3(0, 1, 0);
}
