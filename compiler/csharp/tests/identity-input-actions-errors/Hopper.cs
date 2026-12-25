// The Input System's actions set up in simulated code, in the forms Unity's manual and samples teach: setting one up is
// each machine's own (`void Awake()`), reading it and hearing it is the simulation's, which nothing is said of.
// What reads can't be is identity-actions-errors'.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;

public class Hopper : SimulatedIdentity
{
    InputAction move, jump;
    public InputActionReference fire;
    PlayerControls controls;
    public Vector2 dir;
    public int jumps;

    // The manual's way: the project's actions found as the object starts...
    [On<Events.Spawned>]
    void Begin(Events.Spawned e)
    {
        move = InputSystem.actions.FindAction("Move"); // expect: PCS0548
        jump = InputSystem.actions.FindAction("Jump"); // expect: PCS0548
    }

    // ...and read each tick
    [Simulate]
    void Steer() // expect: PCS0935
    {
        dir = move.ReadValue<Vector2>();
        if (jump.WasPressedThisFrame()) jumps++;
        if (jump.IsPressed()) jumps += 10;
        if (fire.action.triggered) jumps += 100;
        if (jump.WasReleasedThisFrame()) jumps += 1000;
    }

    // The samples' way: a callback on the action
    [On<Events.Spawned>]
    void Wire(Events.Spawned e)
    {
        fire.action.performed += context => jumps++; // expect: PCS0935
    }

    // PlayerInput's way (Send Messages): a method named after the action
    void OnMove(InputValue value)
    {
        dir = value.Get<Vector2>(); // expect: PCS0506
    }

    // A PlayerInput's own actions
    [Simulate]
    void Played()
    {
        if (GetComponent<PlayerInput>().actions != null) jumps = 0; // expect: PCS0542
    }

    // The generated class's way
    [On<Events.Spawned>]
    void Make(Events.Spawned e)
    {
        controls = new PlayerControls(); // expect: PCS0547
    }
}

// The input the tick reads, sampled on the owner's machine: an action read there
public struct Hop : IInput
{
    public bool pressed;

    void Sample(in Devices devices)
    {
        pressed = InputSystem.actions.FindAction("Jump").WasPressedThisFrame(); // expect: PCS0510
    }
}

// The class Unity generates of an .inputactions asset (Generate C# Class), cut to what a game uses
public class PlayerControls : IInputActionCollection2, System.IDisposable
{
    public InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false) => null;
    public void Enable() { }
    public void Disable() { }
    public void Dispose() { }
    public System.Collections.Generic.IEnumerator<InputAction> GetEnumerator() { yield break; }
    System.Collections.IEnumerator System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
}
