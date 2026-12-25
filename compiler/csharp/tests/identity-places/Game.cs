// Every member of Unity's Transform that lowers, for the code's own entity (`transform.forward`) and for an entity it
// holds a reference to (`target.transform.position`), each once. What is in the world's space takes what is above the
// entity: a place through the World's matrix, a rotation by going up the parents. threads.expected pins, for each
// method, whether purrc runs its entities on threads.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Places", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mark = Spawn(new Mark());
        Spawn(new Seeker { target = mark.GetComponent<Mark>() });
        Spawn(new Mover { target = mark.GetComponent<Mark>() });
        Spawn(new Pusher { target = mark.GetComponent<Mark>() });
        Spawn(new Reader { target = mark.GetComponent<Mark>() });
    }
}
