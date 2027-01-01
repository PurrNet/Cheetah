// A game of several inputs (`IInput`): a method takes the ones it wants, by name, and each is sampled and bounded by its
// own code. What the code asks of the player's camera and screen, which goes in the input of a game that has one, goes in
// an input of its own here, beside the game's.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Pilot", tickRate = 30, maxPlayers = 4)]

public struct MovementInput : IInput
{
    [Clamp(-1, 1)] public Vector2 move;
    public bool jump;
}

namespace Aiming
{
    public struct AimInput : IInput
    {
        [Absolute] public float yaw;
        public bool fire;

        void Sample(in Devices devices)
        {
            fire = devices.mouse.left.pressed;
        }

        void Sanitize()
        {
            yaw = Mathf.Clamp(yaw, -180f, 180f);
        }
    }
}

public struct Main : IScene { }

public static class Game
{
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Pilot(), new Owner { player = joined.player });
    }
}

public partial class Pilot : SimulatedIdentity
{
    public Vector2 at;
    public float yaw;
    public int jumps;
    public int shots;
    public Vector3 aim;

    [Simulate, With<Owner>]
    void Move(in MovementInput movement)
    {
        at += movement.move;
        if (Pressed(movement.jump)) jumps++;
    }

    // Both
    [Simulate, With<Owner>]
    void Shoot(in MovementInput movement, in Aiming.AimInput input)
    {
        yaw = input.yaw;
        if (input.fire && !movement.jump) shots++;
    }

    // One of them, and the screen beside it
    [Simulate, With<Owner>]
    void Look(in Aiming.AimInput input)
    {
        if (input.fire) aim = Camera.main.ScreenPointToRay(Input.mousePosition).direction;
    }

    // The screen alone
    [Simulate, With<Owner>]
    void Point()
    {
        aim = Camera.main.ScreenPointToRay(Input.mousePosition).direction;
    }

    static bool Pressed(bool held) => held;

    partial void Steered(int jumps, bool jump);

    // One that only a call which C# leaves out reads
    [Simulate, With<Owner>]
    void Steer(MovementInput movement)
    {
        Steered(jumps++, movement.jump);
        yaw += 1;
    }
}
