// The same for an object only its owner steers: a [With<Owner>] method says so, for its callbacks too, however late a
// spawner gives it the owner, and nothing is left to warn about.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

public class Owned : SimulatedIdentity
{
    [SerializeField] InputActionReference shoot;
    int bullets = 10;

    [On<Events.Spawned>]
    void Listen() => shoot.action.performed += OnShoot;

    [Simulate, With<Owner>]
    void Empty()
    {
        if (bullets == 0) shoot.action.performed -= OnShoot;
    }

    void OnShoot(InputAction.CallbackContext context) => bullets--;
}
