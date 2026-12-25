// A game with an input of its own (`IInput`): what its simulated code asks of the player's camera and screen goes in
// that input, beside its own fields, and its `Sample` copies it first.
// A method that takes the input by name reads the screen through it; one that
// doesn't is handed it.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Gunner", tickRate = 30, maxPlayers = 4)]

public struct Controls : IInput
{
    public bool fire;

    void Sample(in Devices devices)
    {
        fire = devices.keyboard.space.pressed;
    }
}

public struct Main : IScene { }

public static class Game
{
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Gunner(), new Owner { player = joined.player });
    }
}

public class Gunner : SimulatedIdentity
{
    public Vector3 aim;
    public Vector3 shot;
    public int shots;
    public bool sprinting;

    // The input by name: the screen through it
    [Simulate, With<Owner>]
    void Fire(in Controls controls)
    {
        if (!controls.fire) return;
        shot = Camera.main.ScreenToWorldPoint(new Vector3(Input.mousePosition.x, Input.mousePosition.y, 5f));
        shots++;
    }

    // ...and handed it, beside the devices
    [Simulate, With<Owner>]
    public void OnTick()
    {
        sprinting = Input.GetKey(KeyCode.LeftShift);
        aim = Camera.main.ScreenPointToRay(Input.mousePosition).direction;
    }
}
