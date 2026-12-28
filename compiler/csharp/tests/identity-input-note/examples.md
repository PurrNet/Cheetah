# Unity's `Input`

The comment above a method is the Purr it lowers to: its system's parameters, the name aside, and after a colon what
purrc says of its threads; a comment at a line's end is what that line becomes. Each class is a file under `using
PurrNet.Cheetah; using UnityEngine; using static PurrNet.Cheetah.Match;`; who owns what is the test's
`Support.cs`.

**The keys and Unity's buttons and axes.** `Input` read in a method the simulation runs for an object is the devices
of the player who owns it.

```csharp
public class Mover : SimulatedIdentity
{
    public float speed = 5f;
    public Vector3 velocity;
    public int jumps;
    public int slot;

    // system (mut Transform transform, mut Mover mover, Time time, Devices devices, with Owner): across threads
    [Simulate, With<Owner>]
    public void OnTick()
    {
        float x = Input.GetAxisRaw("Horizontal");               // UnityEngine.Axes.Horizontal.Raw(devices): the keys and the stick Unity's defaults give it
        float z = Input.GetAxisRaw("Vertical");
        speed = Input.GetKey(KeyCode.LeftShift) ? 8f : 5f;      // devices.keyboard.leftShift.pressed
        velocity = new Vector3(x, 0, z) * speed;
        transform.localPosition += velocity * Match.deltaTime;
        if (Input.GetButtonDown("Jump")) jumps++;               // UnityEngine.Axes.Jump.Down(devices): Space or the pad's north button
        for (int i = 0; i < 9; i++)
            if (Input.GetKeyDown(KeyCode.Alpha1 + i)) slot = i; // UnityInputDigitDown(devices.keyboard, 1 + i)
    }
}
```

**The Input System's devices**, by their names in the code. The two aliases compile and mean what the bare names do
(`input-system.md`).

```csharp
using UnityEngine.InputSystem;
using Gamepad = UnityEngine.InputSystem.Gamepad;
using Keyboard = UnityEngine.InputSystem.Keyboard;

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
```

**A value a plain script works out.** The script sets the game's `IInput` struct every frame, and the player's input
sends it (`set-input.md`). Simulated code may also read `Input.mousePosition` and ask the camera itself, which is
sampled for it the same way (`screen.md`).

```csharp
using PurrNet.Cheetah.Unity;

public struct Aim : IInput
{
    [Absolute] public Vector3 at;       // kept while a late player's input is guessed
    [DontExtrapolate] public bool fire; // let go at once
    [Accumulate] public Vector2 kick;   // added up until a tick takes it
    [Accumulate] public bool reload;    // true in one tick
}

public class Cursor : MonoBehaviour
{
    void Update() => PurrRunner.current.SetInput(new Aim
    {
        at = Camera.main.ScreenToWorldPoint(Input.mousePosition),
        fire = Input.GetMouseButton(0),
        kick = new Vector2(Input.GetAxisRaw("Mouse X"), Input.GetAxisRaw("Mouse Y")), // this frame's
        reload = Input.GetKeyDown(KeyCode.R),
    });
}

public class Turret : SimulatedIdentity
{
    public Vector3 target;
    public int shots;

    // system (mut Turret turret, Aim aim, with Owner): across threads
    [Simulate, With<Owner>]
    void OnTick(in Aim aim)
    {
        target = aim.at;
        if (aim.fire) shots++;
        if (aim.reload) shots = 0;
    }
}

public class Crosshair : SimulatedIdentity
{
    [Local] public Vector3 shown;

    [View]
    void Show() => shown = Input.mousePosition;                 // this machine's mouse, this frame's
}
```
