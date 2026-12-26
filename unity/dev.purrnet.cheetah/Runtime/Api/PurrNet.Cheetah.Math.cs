// Math.Hash of Unity's own whole-numbered vectors. Unity turns them into Unity.Mathematics' by itself from 6000.5 on, and
// before it `Math.Hash(cell)` had no form that takes one.

using UnityEngine;

namespace PurrNet.Cheetah
{
    public static partial class Math
    {
        /// <summary>
        /// A random-looking int from 0 to 2147483647. The same value always gives the same number:
        /// <c>Math.Hash(cell) % 6</c>.
        /// </summary>
        public static int Hash(Vector2Int value) => throw PlainCSharp.Simulated("Math.Hash");

        /// <summary>
        /// A random-looking int from 0 to 2147483647. The same value always gives the same number:
        /// <c>Math.Hash(cell) % 6</c>.
        /// </summary>
        public static int Hash(Vector3Int value) => throw PlainCSharp.Simulated("Math.Hash");
    }
}
