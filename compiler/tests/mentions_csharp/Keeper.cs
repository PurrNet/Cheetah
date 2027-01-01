// Which of a C# game's types are objects in the store (compiler/src/mentions.h): its classes that are mentioned off the list,
// and none of its structs, in a namespace or not. Two classes have the name of a struct of the engine's and the one the front
// end has for a struct of Unity's.
//
// The lists and maps that only a local has, and a method that makes them for one, are values (near, order, by, List<float>);
// one that a field has too is an object.
//
// In the store: Arena.TrackedTransform, List<Arena.Score>, UnityKeyframe, List<byte>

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
        public List<byte> had = new List<byte>();

        static List<float> Near(int count)
        {
            var near = new List<float>();
            for (var i = 0; i < count; i++) near.Add(i);
            return near;
        }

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
            var near = Near(3);
            near.Sort((a, b) => b.CompareTo(a));
            foreach (var at in near)
                if (at > 1 && near.Count > 1) seen += (int)at;
            var by = new Dictionary<int, long>();
            by[near.Count] = 2;
            if (by.TryGetValue(3, out var there)) seen += (int)there;
            var kept = new List<byte>();
            kept.Add(1);
            had = kept;
            seen += one.hp + two.hp + pair.score.points + (int)pair.ray.origin.x;
        }
    }
}
