// A Rigidbody2D kept in a field from the object's own GetComponent: the entity's own body. Push, subscribed to the
// Bell's `Rang`, pushes it up at once by 2 (a 2 kilogram ball: 1 meter a second, which the step after has); the lambda
// subscribed after it pushes it right by 4 on the Bell's second ring. A raise calls both for this ball: what they use
// of the body is the ball's, handed by the raise as a call through a reference hands it.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public Bell bell;
    public int pushes;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        bell.Rang += Push; // expect: PCS0938
        bell.Rang += rung =>
        {
            if (rung == 2)
                rb.AddForce(Vector2.right * 4, ForceMode2D.Impulse);
        };
    }

    void Push(int rung)
    {
        pushes += 1;
        rb.AddForce(Vector2.up * 2, ForceMode2D.Impulse);
    }
}
