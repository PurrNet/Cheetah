using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.InputSystem;
using Gamepad = UnityEngine.InputSystem.Gamepad;
using Keyboard = UnityEngine.InputSystem.Keyboard;
using Mouse = UnityEngine.InputSystem.Mouse;
using TouchPhase = UnityEngine.TouchPhase;

// What is refused of Unity's `Input` and of the Input System's devices, each once, and the two hints.
// What lowers is in ../identity-input.
public class Keyed : SimulatedIdentity
{
    public KeyCode useKey = KeyCode.E;
    public string fireButton = "Fire1";
    public string dashButton = "Dash";        // No name of the folder's Input Manager (Unity's defaults)
    public string moveButton = "Horizontal";  // An axis, read as a button
    public string pickedButton = "Jump";      // Given a name chosen while the game runs
    public Vector3 aim;
    public int n;
    public Keyed other;

    public struct Tapped : IEvent { }

    // A key, a button or an axis the code can't name
    [Simulate, With<Owner>]
    void Named()
    {
        if (Input.GetKeyDown(useKey)) n++; // a key set in the Inspector: Rebound.cs, ../identity-keys
        if (Input.GetKey(fireButton)) n++; // expect: PCS0510
        if (Input.GetButton(fireButton)) n++; // a name set in the Inspector: ../identity-axes
        if (Input.GetButton(n > 0 ? "Jump" : "Fire1")) n++; // expect: PCS0510
        if (Input.GetAxisRaw(n > 0 ? "Horizontal" : "Vertical") > 0) n++; // expect: PCS0510
        if (Input.GetButtonDown(dashButton)) n++; // expect: PCS0510
        if (Input.GetButton(moveButton)) n++; // expect: PCS0510
        if (Input.GetButtonUp(pickedButton)) n++;
        pickedButton = fireButton; // expect: PCS0510
        if (Input.GetButton("Dash")) n++; // expect: PCS0510
        if (Input.GetAxis("Strafe") > 0) n++; // expect: PCS0510
        if (Input.GetButton("Horizontal")) n++; // expect: PCS0510
        if (Input.GetKey(KeyCode.F13)) n++; // expect: PCS0510
        if (Input.GetKey("hyper")) n++; // expect: PCS0510
        if (Input.GetMouseButton(7)) n++; // expect: PCS0510
        if (Input.anyKeyDown) n++; // expect: PCS0510
        if (Input.inputString.Length > 0) n++; // expect: PCS0510
    }

    // This machine's screen: a place in its pixels kept (what the code asks of the camera is in ../identity-screen,
    // and its refusals in Pointed.cs)
    [Simulate, With<Owner>]
    void Screen()
    {
        aim = Input.mousePosition; // expect: PCS0510
        aim = Mouse.current.position.ReadValue(); // expect: PCS0510
    }

    // The screen's fingers: what the simulation's touch screen has none of, a finger's place it can't sample, and a
    // finger kept as a value (what lowers is in ../identity-fingers)
    [Simulate, With<Owner>]
    void Fingers()
    {
        if (Input.GetTouch(0).tapCount > 1) n++; // expect: PCS0510
        if (Input.GetTouch(n).position.x > 0) n++; // expect: PCS0510
        Touch kept = Input.GetTouch(0); // expect: PCS0510
        kept = Input.GetTouch(1);
        if (kept.phase == TouchPhase.Began) n++;
        for (int i = 0; i < Input.touchCount; i++)
        {
            Touch moving = Input.GetTouch(n + i); // expect: PCS0510
            if (moving.phase == TouchPhase.Moved) n++;
        }
        if (Touchscreen.current.primaryTouch.tapCount.ReadValue() > 1) n++; // expect: PCS0510
        if (Touchscreen.current.touches[0].position.ReadValue().x > 0) n++; // expect: PCS0510
    }

    // The Input System's devices
    [Simulate, With<Owner>]
    void Devices()
    {
        var keys = Keyboard.current;
        if (keys.contextMenuKey.isPressed) n++; // expect: PCS0510
        if (keys.anyKey.isPressed) n++; // expect: PCS0510
        if (keys.shiftKey.isPressed) n++; // expect: PCS0510
        if (keys[Key.ContextMenu].isPressed) n++; // expect: PCS0510
        if (keys[(Key)n].isPressed) n++; // expect: PCS0510
        if (Keyboard.current?.spaceKey.isPressed == true) n++; // expect: PCS0510
        if (Gamepad.current.leftTrigger.wasPressedThisFrame) n++; // expect: PCS0510
        if (Gamepad.current.leftStick.up.isPressed) n++; // expect: PCS0510
        // A local that names a device is the device it was given, once: said where it is declared, and there alone
        var later = Keyboard.current; // expect: PCS0510
        later = Keyboard.current;
        if (later.spaceKey.isPressed) n++;
    }

    // Devices are a tick's, of the player the object is owned by: none for another entity's method, for what runs
    // later, for a coroutine
    [Simulate, With<Owner>]
    void Passed()
    {
        Steer();
        other.Steer(); // expect: PCS0510 PCS0906
        Invoke(nameof(Steer), 1f); // expect: PCS0510
        StartCoroutine(Waits()); // expect: PCS0915
        if (Held) n++;
    }

    void Steer()
    {
        if (Input.GetKey(KeyCode.A)) n--;
    }

    IEnumerator Waits()
    {
        yield return null;
        if (Input.GetKey(KeyCode.W)) n++; // expect: PCS0510
        Steer(); // expect: PCS0510
    }

    public bool Held => Input.GetKey(KeyCode.P); // expect: PCS0521

    [Command]
    void Fire([Sender] PlayerID sender = default)
    {
        if (Input.GetKey(KeyCode.C)) n++; // expect: PCS0510
    }

    [Local, On<Tapped>]
    void Shown(Tapped tapped)
    {
        if (Input.GetKey(KeyCode.H)) n++; // expect: PCS0506 PCS0925
    }

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined joined)
    {
        if (Input.GetKey(KeyCode.J)) n++; // expect: PCS0510
    }

    // An object's own method reads its owner's input: nothing is said of it
    [Simulate]
    void Unowned()
    {
        if (Input.GetKey(KeyCode.U)) n++;
        n += (int)Input.GetAxis("Vertical"); // expect: PCS0934
    }
}

public struct Paused : ISingleton
{
    public bool on;
}

public static class Pausing
{
    // Once a tick, for no object: the host's devices, which is said
    [Simulate]
    static void Toggle(ref Paused paused) // expect: PCS0935
    {
        if (Input.GetKeyDown(KeyCode.Escape)) paused.on = !paused.on;
    }
}
