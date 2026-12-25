using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using static PurrNet.Cheetah.Results;
using Debug = UnityEngine.Debug;

namespace Arena
{
    public class Body : SimulatedIdentity
    {
        [Position] public Vector2 position;
        public Vector2 velocity;
        [Local] public float flash;
        [Local] public Color shade; // What this machine shows it in
        [Local] public Mesh badge; // Unity's own, which a script or the Inspector gives

        [On<Hit>, Local]
        void ShowHit(Hit hit) => flash = 0.25f;

        [On<Died>, Local]
        void ShowDeath([Verified] Died died) => Debug.Log($"died at {position}"); // expect: PCS0925

        // A view's Time.deltaTime is the frame's
        [View]
        void Show()
        {
            flash = Mathf.Max(0, flash - Time.deltaTime);
            shade = flash > 0 ? Color.white : Color.yellow;
        }
    }

    public static partial class Game
    {
        [Simulate]
        static void Count(ref Board board, Query<BodyRow> bodies)
        {
            var total = 0;
            Parallel.ForEach(bodies, b =>
            {
                if (b.body.velocity.x > 0) b.entity.Send(new Died());
            });
            foreach (var b in bodies) total += 1;
            board.points = Biggest(total, board.points);
        }

        static Result<int, ParseError> ParseScore(string text)
        {
            if (text.Length == 0) return Fail(ParseError.Empty);
            var score = 0;
            for (var i = 0; i < text.Length; i++)
            {
                var digit = "0123456789".IndexOf(text.Substring(i, 1));
                if (digit < 0) return Fail(ParseError.NotANumber);
                score = score * 10 + digit;
            }
            return score;
        }

        static Result<int, ParseError> Doubled(string text)
        {
            var score = ParseScore(text).Try();
            return score * 2;
        }

        static int? Find(int count, int wanted)
        {
            if (count == wanted) return count;
            return null;
        }

        static T Biggest<T>(T a, T b) where T : IComparable<T> => a.CompareTo(b) > 0 ? a : b;
    }
}
