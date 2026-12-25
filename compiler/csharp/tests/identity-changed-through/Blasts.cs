using PurrNet.Cheetah;
using UnityEngine;

public class Blasts : SimulatedIdentity
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        var bomber = Spawn(new Bomber());
        Spawn(new Bomb { ownerPlayer = bomber.GetComponent<Bomber>() });
        Spawn(new Blasts());
    }

    [Simulate]
    void Tick()
    {
        foreach (var bomb in FindAll<Bomb>())
        {
            if (bomb.fuse == 1 && bomb.ownerPlayer != null)
                bomb.ownerPlayer.score = bomb.ownerPlayer.score + 2;
            if (bomb.fuse == 2 && bomb.ownerPlayer != null)
                bomb.ownerPlayer.Lose(1);
        }
    }
}
