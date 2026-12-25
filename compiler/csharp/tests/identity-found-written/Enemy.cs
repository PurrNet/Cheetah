using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Poison", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Enemy : SimulatedIdentity
{
    public int hp = 3;
    public bool dead;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Enemy());
        Spawn(new Poison());
    }
}
