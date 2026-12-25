using PurrNet.Cheetah;
using UnityEngine;

// The project's own Input Manager (ProjectSettings/InputManager.asset beside this file): names it added, a default
// whose keys it changed, a joystick's axes by their numbers, dead zones, sensitivities and axes inverted. Each name is
// read as Unity reads every entry the project gives it.
public class Racer : SimulatedIdentity
{
    public float steer, strafe, throttle, pitch, dpad, look, brake;
    public int sprints, sprinting, jumps, shots;
    public string fireButton = "Fire1"; // Names the Inspector may set, read as names: the names they are given by name
    public string moveAxis = "Strafe";
    public int fired;
    public float moved;

    [Simulate, With<Owner>]
    public void OnTick()
    {
        steer = Input.GetAxisRaw("Horizontal");             // the project's keys, J and L, and no stick
        strafe = Input.GetAxisRaw("Strafe");                // Q and E, or the right stick past 0.25, twice as far
        throttle = Input.GetAxisRaw("Throttle");            // the triggers' axis, inverted: the right trigger is up
        pitch = Input.GetAxisRaw("Pitch");                  // the right stick's Y, down as Unity's joystick axes are
        dpad = Input.GetAxisRaw("Dpad X");
        look = Input.GetAxisRaw("Mouse X");                 // the mouse at the project's sensitivity, 0.5
        brake = Input.GetAxisRaw("Brake");                  // X, inverted
        if (Input.GetButtonDown("Sprint")) sprints++;       // left Shift or the left stick pressed in
        if (Input.GetButton("Sprint")) sprinting++;
        if (Input.GetButtonUp("Jump")) jumps++;
        if (Input.GetButton("Fire1")) shots++;
        if (Input.GetButtonDown(fireButton)) fired++;       // Fire1 as it goes down, then Jump
        moved = Input.GetAxisRaw(moveAxis);                 // Strafe, then Horizontal
        if (fired == 2)
        {
            fireButton = "Jump";
            moveAxis = "Horizontal";
        }
    }
}
