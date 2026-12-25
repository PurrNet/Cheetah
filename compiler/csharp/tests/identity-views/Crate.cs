// A [View] that moves an object that only shows: `model`, a child that only plain C# names, is Unity's own (its kind is
// "unity"), so the view writes its place with nothing said, where the Crate's own place would be refused (PCS0553,
// ../identity-views-errors). unity/Identities' Views scene runs it (ViewsTests.AViewMovesAnObjectThatOnlyShows).
using UnityEngine;
using PurrNet.Cheetah;

public class Crate : SimulatedIdentity
{
    public int knocks;
    public Transform model;                                    // a child that only shows
    [Local] public float shake;

    [On<Damage>] void Knocked(Damage d) => knocks++;                   // simulation

    [On<Damage>, Local] void ShowKnock(Damage d) => shake = 0.5f;      // this machine, when it hears the knock

    [View]                                                     // this machine, every frame
    void Show()
    {
        shake = Mathf.Max(0, shake - Time.deltaTime);
        model.localPosition = new Vector3(Mathf.Sin(Time.time * 60) * shake * 0.1f, 0, 0);
    }

    // The object's own body and animator, handed as [Simulate] is handed them, and read: "own", found once and kept;
    // where the object has none the view isn't called
    [View]
    void ShowSpeed(PurrRigidbody rb, PurrAnimator animator)
    {
        if (rb.linearVelocity.magnitude > 1 && !rb.IsSleeping())
            animator.SetFloat("speed", rb.linearVelocity.magnitude);
    }

    // ...and its character controller, the package's: Unity's own the match doesn't move
    [View]
    void ShowLanding(PurrCharacterController controller)
    {
        if (controller.isGrounded && controller.velocity.y < 0) shake = 0.1f;
    }
}
