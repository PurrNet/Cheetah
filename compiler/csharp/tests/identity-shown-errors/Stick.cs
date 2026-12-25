// A helper with a line that sets one of Unity's objects may be [ViewCall], or a [View] itself where all of it should run every
// frame (PCS0548): a View or a [ViewCall] runs once, which a player who joins later never sees.
using PurrNet.Cheetah;
using UnityEngine;

public class Stick : SimulatedIdentity
{
    public bool raiseForehand;
    public GameObject forehandUp;
    public GameObject forehandDown;

    [On<Events.Spawned>]
    void Begin() => ApplyStick();

    [OnChanged(nameof(raiseForehand))]
    void OnStickChanged() => ApplyStick();

    void ApplyStick()
    {
        forehandUp.SetActive(raiseForehand); // expect: PCS0548
        forehandDown.SetActive(!raiseForehand); // expect: PCS0548
    }

    [Simulate, With<Owner>]
    void Control()
    {
        if (Input.GetKeyDown(KeyCode.Mouse0))
            raiseForehand = !raiseForehand;
    }
}
