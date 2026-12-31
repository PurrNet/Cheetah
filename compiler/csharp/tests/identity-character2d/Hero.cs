// A 2D character run by its own code: its object's controller, named in the method or kept in a field; every setting read
// and set; and what a machine shows of it.

using PurrNet.Cheetah;
using UnityEngine;

public class Hero : SimulatedIdentity
{
    PurrCharacterController2D mine;
    public float topSpeed = 14, acceleration = 40, jump = 8, wanted = 1;
    public bool jumps, tuned;
    public float fastest, highest, was;
    [Local] public float shown;

    [On<Events.Spawned>]
    void Find() => mine = GetComponent<PurrCharacterController2D>();

    [Simulate]
    void Run()
    {
        var controller = GetComponent<PurrCharacterController2D>();
        float speed = Mathf.MoveTowards(controller.groundSpeed, wanted * topSpeed, acceleration * Match.deltaTime);
        if (jumps && controller.isGrounded)
        {
            jumps = false;
            controller.velocity += controller.groundNormal * jump;
        }
        controller.SimpleMove(speed);
        fastest = Mathf.Max(fastest, controller.groundSpeed);
        highest = Mathf.Max(highest, GetComponent<PurrRigidbody2D>().position.y);
    }

    [Simulate]
    void Tune(PurrCharacterController2D controller)
    {
        if (!tuned)
            return;
        tuned = false;
        controller.slopeLimit = 60;
        controller.stickSpeed += 1;
        controller.gravityScale *= 2;
        controller.layerMask = LayerMask.GetMask("Default");
        controller.layerMask |= 1 << 8;
    }

    [Simulate]
    void Kept() => was = mine.velocity.x + mine.Previous().groundSpeed;

    [View]
    void Show(PurrCharacterController2D controller) => shown = controller.isGrounded ? controller.groundSpeed : 0;
}
