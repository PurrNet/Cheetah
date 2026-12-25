// Actions the build can't follow: no limit, and a hint that says to write one

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

public class Lost : SimulatedIdentity
{
    InputAction made, given, twice;
    public Vector2 dir;
    public float sum;

    void Awake()
    {
        made = new InputAction();
        twice = InputSystem.actions.FindAction("Move");
        if (sum > 0f) twice = new InputAction();
    }

    public void Give(InputAction action) => given = action;

    [Simulate, With<Owner>]
    void Tick()
    {
        dir = made.ReadValue<Vector2>(); // expect: PCS0943
        sum += given.ReadValue<float>(); // expect: PCS0943
        dir += twice.ReadValue<Vector2>(); // expect: PCS0943
        // Limited where it is read: nothing to say
        dir += Vector2.ClampMagnitude(made.ReadValue<Vector2>(), 1f);
        dir += given.ReadValue<Vector2>().normalized;
    }
}
