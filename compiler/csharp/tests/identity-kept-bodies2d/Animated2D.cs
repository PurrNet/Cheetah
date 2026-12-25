// A kept body's value handed to a View, as a platformer's player has it: `rb` keeps the object's own Rigidbody2D,
// the line that sets its speed is the simulation's, and the View after it, which hands Unity's Animator the speed,
// is sent each tick with `rb.velocity` as the entity's Body has it at the View's line (Identity.Shown: Value)

using PurrNet.Cheetah;
using UnityEngine;

public partial class Animated2D : SimulatedIdentity
{
    public Animator animator;
    public float speed = 3;
    private PurrRigidbody2D rb;

    [On<Events.Spawned>]
    void Start()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void FixedUpdate()
    {
        rb.velocity = new Vector2(speed, rb.velocity.y);
        View(() => animator.SetFloat("Speed", Mathf.Abs(rb.velocity.x)));
    }
}
