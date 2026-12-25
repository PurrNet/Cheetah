using PurrNet.Cheetah;
using UnityEngine;

// A key set in the Inspector, each way a Unity script has one: the field is the keys it is given by name, and the
// input sends those and no other.
public class Door : SimulatedIdentity
{
    public KeyCode useKey = KeyCode.E;                       // E, and G where Rules spawns one; F, Start by code
    [SerializeField] KeyCode holdKey = KeyCode.Mouse1;       // the mouse's right button, private and saved
    public KeyCode dropKey;                                  // KeyCode.None: no key until code gives it one
    public bool locked;
    public int opened;
    public int held;
    public int dropped;
    public int usesF;

    [Simulate, With<Owner>]
    public void OnTick()
    {
        if (Input.GetKeyDown(useKey)) opened++;              // UnityEngine.Keys.Door.useKey.Down(devices, door.useKey)
        if (Input.GetKey(holdKey)) held++;
        if (Input.GetKeyUp(dropKey)) dropped++;
        if (useKey == KeyCode.F) usesF++;                    // a key is Unity's number for it
        if (opened == 2) useKey = KeyCode.F;                 // a key by name: one the field can be
        if (held == 3) useKey = locked ? KeyCode.JoystickButton7 : KeyCode.E;
        if (opened == 3) dropKey = KeyCode.Backspace;
    }
}
