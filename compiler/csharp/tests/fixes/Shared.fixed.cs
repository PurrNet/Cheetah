using System;
using UnityEngine;

namespace Shapes
{
    using PurrNet.Cheetah;

    public struct Ring : IComponent
    {
        public float radius;
    }

    public static class Rings
    {
        [Simulate]
        static void Grow(ref Ring ring) => ring.radius = Math.Abs(ring.radius) + 1;
    }
}
