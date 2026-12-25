// Purr's own spelling beside `using UnityEngine;`: `using PurrNet.Cheetah.Builtins;` inside the game's namespace, read
// before the file's own usings, so the names Purr and UnityEngine share (Time, Debug, Random...) are Purr's with no alias.

using UnityEngine;

namespace Balls
{
    using PurrNet.Cheetah;
    using PurrNet.Cheetah.Builtins;
    using static PurrNet.Cheetah.Match;

    public struct Body : IComponent
    {
        [Position] public Vector2 position;
        public Vector2 velocity;
        [Local] public Vector2 shown; // Where this machine shows it: its host engine reads it
    }

    public struct Main : IScene { }

    public static class Game
    {
        [On<Events.EarlySpawned>, With<Main>]
        static void Setup(Events.EarlySpawned spawned) => Spawn(new Body { velocity = new Vector2(1, 2) });

        [Simulate]
        static void Move(ref Body body, in Time time)
        {
            body.position += body.velocity * time.dt;
            Debug.Log($"{body.position}");
            if (Random.Range(0, 2) == 0) body.velocity.x = -body.velocity.x;
        }

        [View, Native]
        static void ShowBody(ref Body body) => body.shown = body.position;
    }
}
