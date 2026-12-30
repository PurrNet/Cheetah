using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Sets the own size of its object's collider as the match goes (the Sizes2D scene), by `kind`: a box, a ball and a capsule of
    // scaled objects with no body, and the box of a crate that rests on a floor. It asks how high each is by rays down at its
    // middle, 0.7 along x and 1.2 along x, as its twin does Unity's own (UnityShaper2D). A box that Auto Tiling makes 10
    // meters wide it leaves alone, and asks on either side of its end
    public class Shaper2D : SimulatedIdentity
    {
        public const int Every = 40, Stages = 5, Rays = 3;

        public int kind;
        public List<float> tops = new List<float>();
        public int ticks;

        [Simulate]
        void Shape()
        {
            ticks += 1;
            if (ticks >= (Stages + 1) * Every) return;
            var stage = ticks / Every;
            if (ticks % Every == 0)
            {
                if (kind == 0)
                {
                    var box = GetComponent<BoxCollider2D>();
                    box.size = BoxSize(stage);
                    box.edgeRadius = stage == 2 ? 0.25f : 0;
                    box.offset = BoxOffset(stage);
                }
                else if (kind == 1)
                    GetComponent<CircleCollider2D>().radius = Radius(stage);
                else if (kind == 2)
                {
                    var pill = GetComponent<CapsuleCollider2D>();
                    pill.size = PillSize(stage);
                    pill.direction = stage == 1 || stage == 4 ? CapsuleDirection2D.Horizontal : CapsuleDirection2D.Vertical;
                }
                else if (kind == 3)
                    GetComponent<BoxCollider2D>().size = Vector2.one * Crate(stage);
            }
            if (ticks % Every != Every - 2) return;
            var at = transform.position;
            tops.Add(Top(at));
            if (kind == 3) return;
            tops.Add(Top(at + new Vector3(kind == 4 ? 4.9f : 0.7f, 0, 0)));
            tops.Add(Top(at + new Vector3(kind == 4 ? 5.1f : 1.2f, 0, 0)));
        }

        public static Vector2 BoxSize(int stage)
        {
            if (stage == 1) return new Vector2(3, 2);
            if (stage == 2) return new Vector2(2, 1);
            if (stage == 3) return new Vector2(0.02f, 2);
            return new Vector2(1, 1);
        }

        public static Vector2 BoxOffset(int stage) => stage == 1 ? new Vector2(0, 0.5f) : new Vector2(0, 0);
        public static float Radius(int stage) => stage == 1 ? 1.25f : stage == 2 ? 0.75f : stage == 3 ? 0.1f : 0.5f;
        public static Vector2 PillSize(int stage) => stage == 1 ? new Vector2(4, 1) : stage == 2 ? new Vector2(1, 4) : stage == 3 ? new Vector2(3, 1) : new Vector2(1, 2);
        public static float Crate(int stage) => stage == 1 ? 2 : stage == 2 ? 0.5f : stage == 3 ? 3 : 1;

        // How high what a ray down at a place meets is, or -100
        static float Top(Vector2 at)
        {
            var hit = Physics2D.Raycast(at + new Vector2(0, 8), Vector2.down, 16);
            return hit ? hit.point.y : -100;
        }
    }
}
