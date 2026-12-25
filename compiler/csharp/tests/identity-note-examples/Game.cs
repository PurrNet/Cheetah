using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public static class Game                          // a player joining is the match's event, sent to no object: static
{
    // event(PlayerJoined joined) ()
    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined joined) => Spawn(new Player(), new Body(), new Owner { player = joined.player });
}
