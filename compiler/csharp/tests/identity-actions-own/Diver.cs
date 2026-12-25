// Actions read in a game with an input of its own: what the code reads of them goes
// beside the game's fields, in the one input a player sends

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

public struct DiverInput : IInput
{
    public Vector2 aim;

    void Sample(in Devices devices) => aim = devices.mouse.delta;
}

public class Diver : SimulatedIdentity
{
    InputAction dive;
    public Vector2 aimed;
    public int dives, heard;

    void Awake() => dive = InputSystem.actions.FindAction("Dive");

    [On<Events.Spawned>]
    void Listen() => dive.performed += _ => heard++;

    [Simulate, With<Owner>]
    void Swim(DiverInput input)
    {
        aimed += input.aim;
        if (dive.WasPressedThisFrame()) dives++;
    }
}
