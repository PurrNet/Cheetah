// A tag set in the Inspector: a string field of a
// simulated class read as a tag is the tags it is given by name, the one it is declared with and those the code gives
// it, each a tag the code names. In a Unity project the build adds the tags the Inspector gives its objects.
//
// compiler/tests/e2e/identity_tag_fields_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Tag fields", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var target = Spawn(new Target()).GetComponent<Target>();
        Spawn(new Guard { watched = target });
    }
}
