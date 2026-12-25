// The Input System's actions: no View wrap is offered where a line of simulated code reaches them (PCS0548), as the
// View would read this machine's player's actions; the words say to set it up in Awake

using PurrNet.Cheetah;
using UnityEngine.InputSystem;

public class Pressed : SimulatedIdentity
{
    InputAction jump;

    [On<Events.Spawned>]
    void Begin(Events.Spawned e)
    {
        jump = InputSystem.actions.FindAction("Jump");
    }
}
