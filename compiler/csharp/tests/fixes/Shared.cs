using System;
using PurrNet.Cheetah;
using UnityEngine;

namespace Shapes
{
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
