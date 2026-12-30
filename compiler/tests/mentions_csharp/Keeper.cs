// Which of a C# game's types are objects in the store (compiler/src/mentions.h): its classes that are mentioned off the list,
// and none of its structs, in a namespace or not. Two classes have the name of a struct of the engine's and the one the front
// end has for a struct of Unity's.
//
// In the store: Arena.TrackedTransform, List<Arena.Score>, UnityKeyframe

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public struct Main : IScene { }
public class UnityKeyframe { public int hp; }

namespace Arena
{
    public struct Score { public int points; }
    public class TrackedTransform { public int hp; }

    public class Keeper : SimulatedIdentity
    {
        public TrackedTransform tracked = new TrackedTransform();
        public UnityKeyframe key = new UnityKeyframe();
        public Score best;
        public List<Score> scores = new List<Score>();
        public Ray aim;
        public int seen;

        [Simulate]
        void Keep()
        {
            var one = tracked;
            tracked.hp++;
            var two = key;
            key.hp++;
            var score = best; // (A copy in C# too, as the ray is and the pair)
            score.points++;
            var ray = aim;
            ray.origin = Vector3.zero;
            var pair = (score, ray);
            foreach (var each in scores)
                seen += each.points;
            seen += one.hp + two.hp + pair.score.points + (int)pair.ray.origin.x;
        }
    }
}
