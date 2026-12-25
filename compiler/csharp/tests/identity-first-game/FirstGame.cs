// The first game again, written the way a Unity developer writes a MonoBehaviour: a class is a component, and its
// methods the code that runs for the entities that have it. Its twin, in static methods, is ../first-game: the two
// lower to the same systems and views, handed the same things, and twin.txt has the test compare their schedules.
// Systems and views run in the order they're written, so Body is written in two parts here, as its twin orders them.

using PurrNet.Cheetah;
using UnityEngine;

public partial class Body
{
    [View]
    void ShowPlayer(in Owner owner, in Session session)
    {
        var color = owner.player == session.player ? Color.yellow : Color.gray;
        shown = position;
        shade = color;
    }
}

public struct Controls : IInput
{
    public Vector2 move;

    void Sample(in Devices devices)
    {
        var keys = devices.keyboard;
        if (keys.d.pressed) move.x += 1;
        if (keys.a.pressed) move.x -= 1;
        if (keys.w.pressed) move.y += 1;
        if (keys.s.pressed) move.y -= 1;
    }
}

public struct Main : IScene { }

public static class FirstGame
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) =>
        Match.Spawn(new Body { velocity = new Vector2(160, 120) }, new Ball());

    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined) =>
        Match.Spawn(new Body { radius = 16 }, new Owner { player = joined.player });
}
