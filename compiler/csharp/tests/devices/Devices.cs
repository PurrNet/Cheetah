// The game of ../identity-input-note written by hand in static methods: its twin, whose schedule must be this one's.
// What Unity reads through `Input` a method here reads of the `Devices` it takes: a key by its name, Unity's axes and
// buttons by the keys and the stick Unity's defaults give them. Each system has the name the identity's method
// lowers to, so the two schedules are compared as they are.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Input", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

// Where this machine points, which its plain C# sets (PurrRunner.SetInput)
public struct Aim : IInput
{
    [Absolute] public float3 at;
}

public struct Crosshair : IComponent
{
    [Local] public float3 shown;
}

public struct Driver : IComponent
{
    public float2 steer;
    public float gas;
    public bool horn;
}

public struct Mover : IComponent
{
    [Default(5f)] public float speed;
    public float3 velocity;
    public int jumps;
    public int slot;
}

public struct Turret : IComponent
{
    public float3 target;
}

public static class Game
{
    // This machine's own devices, this frame's
    [View, Native]
    static void Crosshair_Show(ref Crosshair crosshair, in Devices devices) =>
        crosshair.shown = new float3(devices.mouse.position.x, devices.mouse.position.y, 0);

    [Simulate, With<Owner>]
    static void Driver_Update(ref Driver driver, in Devices devices)
    {
        driver.horn = devices.keyboard.space.pressed;
        if (!devices.gamepad.connected) return;
        driver.steer = devices.gamepad.leftStick;
        driver.gas = devices.gamepad.rightTrigger;
    }

    [Simulate, With<Owner>]
    static void Mover_Update(ref Transform transform, ref Mover mover, in Time time, in Devices devices)
    {
        // Each key by its name: a part of the devices kept whole (`var keys = devices.keyboard;`) is sent whole,
        // every key of it, which is 9 bytes more in this game's input than the keys it reads
        float x = Axis(devices.keyboard.a, devices.keyboard.d, devices.keyboard.leftArrow, devices.keyboard.rightArrow, devices.gamepad.leftStick.x);
        float z = Axis(devices.keyboard.s, devices.keyboard.w, devices.keyboard.downArrow, devices.keyboard.upArrow, devices.gamepad.leftStick.y);
        mover.speed = devices.keyboard.leftShift.pressed ? 8f : 5f;
        mover.velocity = new float3(x, 0, z) * mover.speed;
        transform.localPosition += mover.velocity * time.dt;
        if (devices.keyboard.space.down || devices.gamepad.buttonNorth.down) mover.jumps++;
        for (int i = 0; i < 9; i++)
            if (DigitDown(devices.keyboard, 1 + i)) mover.slot = i;
    }

    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Mover(), new Transform(), new Owner { player = joined.player });
        Spawn(new Driver(), new Owner { player = joined.player });
        Spawn(new Turret(), new Owner { player = joined.player });
        Spawn(new Crosshair());
    }

    [Simulate, With<Owner>]
    static void Turret_Update(ref Turret turret, in Aim aim) => turret.target = aim.at;

    // Unity's axis of two pairs of keys and a stick: -1, 0 or 1 by the keys, or the stick's own number where it is
    // past Unity's dead zone and further out
    static float Axis(Button negative, Button positive, Button otherNegative, Button otherPositive, float stick)
    {
        float value = 0;
        if (positive.pressed || otherPositive.pressed) value += 1;
        if (negative.pressed || otherNegative.pressed) value -= 1;
        if (math.abs(stick) > 0.19f && math.abs(stick) > math.abs(value)) value = stick;
        return value;
    }

    // A digit's key by its number, as it goes down: handed the keyboard, it reads the ten digits and no other key
    static bool DigitDown(Keyboard keys, int n)
    {
        switch (n)
        {
            case 0: return keys.digit0.down;
            case 1: return keys.digit1.down;
            case 2: return keys.digit2.down;
            case 3: return keys.digit3.down;
            case 4: return keys.digit4.down;
            case 5: return keys.digit5.down;
            case 6: return keys.digit6.down;
            case 7: return keys.digit7.down;
            case 8: return keys.digit8.down;
            case 9: return keys.digit9.down;
            default: return false;
        }
    }
}
