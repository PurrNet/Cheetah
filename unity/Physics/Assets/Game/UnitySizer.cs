using System.Collections.Generic;
using UnityEngine;

namespace Yard
{
    // Sizer's twin on the Follows scene's objects that UnityOnlyPhysics keeps Unity's: the same sizes and the same rays, by
    // Unity's own physics. Plain C#, which Unity runs: no simulated class.
    public class UnitySizer : MonoBehaviour
    {
        public Transform[] sized;
        public List<float> tops = new List<float>();
        public int ticks;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks > Sizer.Stages * Sizer.Every) return;
            if (ticks % Sizer.Every == 0)
                foreach (var each in sized)
                    each.localScale = Sizer.Scale(ticks / Sizer.Every);
            if (ticks % Sizer.Every == Sizer.Every - 2)
                foreach (var each in sized)
                {
                    tops.Add(Top(each.position));
                    tops.Add(Top(each.position + new Vector3(0.7f, 0, 0)));
                    tops.Add(Top(each.position + new Vector3(0, 0, 0.7f)));
                }
        }

        static float Top(Vector3 at) => Physics.Raycast(at + new Vector3(0, 8, 0), Vector3.down, out var hit, 16) ? hit.point.y : -100;
    }
}
