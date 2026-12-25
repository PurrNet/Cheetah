// A walker as Unity's tutorials write one, with a CharacterController, unchanged but for its base class: a move along
// the ground from the player's axes, then one of its fall, held to the ground while it's grounded and given a jump from
// it. The Controller scene (Assets/Editor/ControllerSetup.cs) has one on each of its lanes, and UnityWalker does the same
// with Unity's own CharacterController on the same lanes 100 meters off (Assets/Tests/Play/ControllerTests.cs).

using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public float speed = 6, jump = 5, gravity = -20;
    CharacterController controller;
    float fall;
    [On<Events.EarlySpawned>] void OnEarlySpawned(Events.EarlySpawned e) { controller = GetComponent<CharacterController>(); }
    [Simulate] public void OnTick()
    {
        if (controller.isGrounded && fall < 0) fall = -2;
        var move = transform.right * Input.GetAxis("Horizontal") + transform.forward * Input.GetAxis("Vertical");
        controller.Move(move * speed * Match.deltaTime);
        if (Input.GetButtonDown("Jump") && controller.isGrounded) fall = jump;
        fall += gravity * Match.deltaTime;
        controller.Move(Vector3.up * fall * Match.deltaTime);
    }
}
