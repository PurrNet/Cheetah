using PurrNet.Cheetah;
using UnityEngine;

// The walker of Unity's own page of CharacterController.Move, its keys pressed by the tick: `run` until `until`, a jump at `jump`
public class Walker : SimulatedIdentity
{
    public Vector3 run;
    public int until = 100000, jump = -1;
    public float gravity = -9.81f, jumpSpeed = 4.5f;
    public int ticks;
    public bool grounded, sides, above;
    float fall;
    CharacterController controller;

    void Awake() { controller = GetComponent<CharacterController>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (controller.isGrounded && fall < 0) fall = 0;
        if (ticks == jump && controller.isGrounded) fall = jumpSpeed;
        fall += gravity * Match.deltaTime;
        Vector3 move = ticks <= until ? run : Vector3.zero;
        move.y = fall;
        CollisionFlags met = controller.Move(move * Match.deltaTime);
        grounded = controller.isGrounded;
        sides = (met & CollisionFlags.Sides) != 0;
        above = (met & CollisionFlags.Above) != 0;
    }
}
