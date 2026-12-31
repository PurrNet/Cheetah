// Places under parents whose scales mirror and are uneven, with numbers. This game is run: purrc_e2e_identity_places_flipped
// compiles what it lowers to and compares what each entity ends as with what Unity gives for the same objects, measured in
// it (compiler/tests/e2e/identity_places_flipped_test.c). Unity keeps a rotation apart from the scales around it: under a
// scale below zero it is the other way around in the world, and an uneven scale around a turned one changes nothing of it.
// The scene: a rig that is turned, uneven and mirrored along y, an arm under it that is turned, uneven and mirrored along
// x, and under the arm one Doer for each way to change a Transform. And a character turned around by a scale of -1, with a
// gun at 20 degrees.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using UnityEngine;
using Transform = PurrNet.Cheetah.Builtins.Transform;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "PlacesFlipped", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var rig = Spawn(new Holder(), new Transform { localPosition = new Vector3(3, -1, 2), localRotation = Quaternion.Euler(20, 50, -30), localScale = new Vector3(1.5f, -0.75f, 2) }).GetComponent<Holder>();
        var arm = Spawn(new Holder { under = rig }, new Transform { localPosition = new Vector3(1, 2, -1), localRotation = Quaternion.Euler(-35, 15, 70), localScale = new Vector3(-0.5f, 1.25f, 2) }).GetComponent<Holder>();
        for (int way = 0; way < Doer.Ways; way++)
            Spawn(new Doer { way = way, arm = arm }, new Probe(), new Transform { localPosition = new Vector3(1, -2, 0.5f), localRotation = Quaternion.Euler(10, 20, 30), localScale = new Vector3(1, 1.5f, -0.5f) });

        // The everyday one: a character turned around, and the gun it holds
        var character = Spawn(new Holder(), new Transform { localScale = new Vector3(-1, 1, 1) }).GetComponent<Holder>();
        var gun = Spawn(new Gun(), new Holder { under = character }, new Transform { localPosition = new Vector3(1, 0, 0), localRotation = Quaternion.Euler(0, 0, 20), localScale = Vector3.one }).GetComponent<Gun>();
        Spawn(new Watcher { gun = gun });
    }
}
