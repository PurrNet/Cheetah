using PurrNet.Cheetah;
using UnityEngine;

namespace Balls
{
    using PurrNet.Cheetah.Builtins;

    public struct Body : IComponent
    {
        public Vector2 position;
    }

    public static class Game
    {
        [Simulate]
        static void Move(ref Body body, in Time time) => body.position.x += time.dt;
    }
}
