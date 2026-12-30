using System.Collections.Generic;
using UnityEngine;

namespace Yard2D
{
    // Shaper2D's twin on the Sizes2D scene's objects that UnityOnlyPhysics keeps Unity's: the same sizes and the same rays, by
    // Unity's own physics. Plain C#, which Unity runs: no simulated class.
    public class UnityShaper2D : MonoBehaviour
    {
        public int kind;
        public List<float> tops = new List<float>();
        public int ticks;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks >= (Shaper2D.Stages + 1) * Shaper2D.Every) return;
            var stage = ticks / Shaper2D.Every;
            if (ticks % Shaper2D.Every == 0)
            {
                if (kind == 0)
                {
                    var box = GetComponent<BoxCollider2D>();
                    box.size = Shaper2D.BoxSize(stage);
                    box.edgeRadius = stage == 2 ? 0.25f : 0;
                    box.offset = Shaper2D.BoxOffset(stage);
                }
                else if (kind == 1)
                    GetComponent<CircleCollider2D>().radius = Shaper2D.Radius(stage);
                else if (kind == 2)
                {
                    var pill = GetComponent<CapsuleCollider2D>();
                    pill.size = Shaper2D.PillSize(stage);
                    pill.direction = stage == 1 || stage == 4 ? CapsuleDirection2D.Horizontal : CapsuleDirection2D.Vertical;
                }
                else if (kind == 3)
                    GetComponent<BoxCollider2D>().size = Vector2.one * Shaper2D.Crate(stage);
            }
            if (ticks % Shaper2D.Every != Shaper2D.Every - 2) return;
            var at = transform.position;
            tops.Add(Top(at));
            if (kind == 3) return;
            tops.Add(Top(at + new Vector3(kind == 4 ? 4.9f : 0.7f, 0, 0)));
            tops.Add(Top(at + new Vector3(kind == 4 ? 5.1f : 1.2f, 0, 0)));
        }

        // (Shaper2D's)
        static float Top(Vector2 at)
        {
            var hit = Physics2D.Raycast(at + new Vector2(0, 8), Vector2.down, 16);
            return hit ? hit.point.y : -100;
        }
    }
}
