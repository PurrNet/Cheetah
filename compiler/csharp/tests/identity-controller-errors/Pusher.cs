// What a simulated CharacterController refuses: another object's as the tick started moved or set, one set or moved
// inside another's change, one made with `new`, what is
// always on (enableOverlapRecovery), a Collider's members but `enabled`, which the simulation's controller isn't one
// of, and a size set inside an expression.

using PurrNet.Cheetah;
using UnityEngine;

public class Pusher : SimulatedIdentity
{
    public Runner other;
    CharacterController controller;
    float height;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) { controller = GetComponent<CharacterController>(); }

    [Simulate] public void OnTick()
    {
        controller.Move(Vector3.forward * Match.deltaTime);
        other.GetComponent<CharacterController>().Move(Vector3.up * Match.deltaTime);
        other.GetComponent<CharacterController>().enabled = false;
        other.GetComponent<CharacterController>().Previous().Move(Vector3.up); // expect: PCS0528
        other.GetComponent<CharacterController>().Previous().height = 2; // expect: PCS0528
        other.told = (int)other.GetComponent<CharacterController>().Move(Vector3.up); // expect: PCS0528
        GetComponent<CharacterController>()?.Move(Vector3.up); // expect: PCS0132
        if (controller.detectCollisions)
            controller.enableOverlapRecovery = false; // expect: PCS0533
        var body = controller.attachedRigidbody; // expect: PCS0533
        var near = controller.ClosestPoint(Vector3.zero); // expect: PCS0533
        height = (controller.height = 2) + 1; // expect: PCS0533
    }

    [Simulate]
    void Make() { var made = new CharacterController(); } // expect: PCS0533
}
