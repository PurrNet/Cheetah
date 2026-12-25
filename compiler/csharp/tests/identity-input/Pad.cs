using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;
// `Keyboard`, `Mouse`, `Gamepad` and `Pointer` bare, beside `using PurrNet.Cheetah;`: the simulation's own (what
// `Devices` is made of) are PurrNet.Cheetah.Builtins', so these are the Input System's, as in any Unity script.
// An alias for them (../identity-screen/Turret.cs) compiles and means the same.

// The Input System's devices, read where they are: `Keyboard.current`, `Mouse.current`, `Gamepad.current`.
public class Pad : SimulatedIdentity
{
    public Vector2 move;
    public Vector2 look;
    public float gas;
    public float turn;
    public bool braking;
    public bool firing;
    public bool there;
    public int jumps;
    public int presses;
    [Local] public Vector2 cursor;

    // system Pad_Update(mut Pad ownPad, Devices devices, with Owner)
    [Simulate, With<Owner>]
    public void OnTick()
    {
        // A device named by a local is the device; a keyboard and a mouse are always there to the simulation
        var keys = Keyboard.current;
        if (keys == null) return;
        if (keys.spaceKey.wasPressedThisFrame) jumps++;
        if (keys[Key.Enter].isPressed) jumps += 100;
        if (Keyboard.current.leftShiftKey.wasReleasedThisFrame) jumps += 10000;
        var up = keys.wKey;                                     // a control named by a local, too
        if (up.isPressed) jumps += 1000000;

        var mouse = Mouse.current;
        firing = mouse.leftButton.isPressed;
        look = mouse.delta.ReadValue();
        look.x += mouse.delta.x.ReadValue() * 100;
        look.y += Mouse.current.scroll.ReadValue().y * 100;
        if (Mouse.current != null && Pointer.current.press.wasPressedThisFrame) presses++;

        // A gamepad may be missing, and says so
        var pad = Gamepad.current;
        there = pad != null;
        if (pad == null) return;
        move = pad.leftStick.ReadValue() + pad.dpad.ReadValue();
        turn = pad.rightStick.x.ReadValue();
        gas = pad.rightTrigger.ReadValue() + pad.buttonNorth.ReadValue() * 10;
        braking = pad.leftTrigger.isPressed;                    // a trigger is a number: pressed from 0.5
        if (pad.buttonSouth.wasPressedThisFrame || pad.aButton.wasReleasedThisFrame) presses += 100;
        if (pad.dpad.up.isPressed || pad.startButton.isPressed || pad.leftShoulder.isPressed) presses += 10000;
    }

    // This machine's own, this frame's: where the mouse is on its screen (a static view, as Player's)
    [View, Native]
    static void Show(Pad pad)
    {
        pad.cursor = Mouse.current.position.ReadValue();
    }
}
