using UnityEngine.InputSystem;
using Gamepad = UnityEngine.InputSystem.Gamepad;
using Keyboard = UnityEngine.InputSystem.Keyboard;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Driver : SimulatedIdentity
{
    public Vector2 steer;
    public float gas;
    public bool horn;

    // system (mut Driver driver, Devices devices, with Owner): across threads
    [Simulate, With<Owner>]
    public void OnTick()
    {
        var keys = Keyboard.current;
        horn = keys.spaceKey.isPressed;                         // devices.keyboard.space.pressed
        var pad = Gamepad.current;
        if (pad == null) return;                                // if (!devices.gamepad.connected) return;
        steer = pad.leftStick.ReadValue();                      // devices.gamepad.leftStick
        gas = pad.rightTrigger.ReadValue();
    }
}
