using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using UnityEngine;

namespace Balls
{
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
