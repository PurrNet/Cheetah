using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Sizes the objects of its field as the match goes (the Follows scene), each a collider alone or on a body, and asks how
    // high each is by rays down at its middle, 0.7 along x and 0.7 along z, as its twin does Unity's own (UnitySizer)
    public class Sizer : SimulatedIdentity
    {
        public const int Every = 10, Stages = 6, Rays = 3;

        public Transform[] sized;
        public List<float> tops = new List<float>();
        public int ticks;

        [Simulate]
        void Size()
        {
            ticks += 1;
            if (ticks > Stages * Every) return;
            if (ticks % Every == 0)
                foreach (var each in sized)
                    each.localScale = Scale(ticks / Every);
            if (ticks % Every == Every - 2)
                foreach (var each in sized)
                {
                    tops.Add(Top(each.position));
                    tops.Add(Top(each.position + new Vector3(0.7f, 0, 0)));
                    tops.Add(Top(each.position + new Vector3(0, 0, 0.7f)));
                }
        }

        public static Vector3 Scale(int stage)
        {
            if (stage == 1) return new Vector3(2, 3, 1);
            if (stage == 2) return new Vector3(-2, 1, 1);
            if (stage == 3) return new Vector3(0, 0, 0);
            if (stage == 4) return new Vector3(2, 0, 1);
            return new Vector3(1, 1, 1);
        }

        // How high what a ray down at a place meets is, or -100
        static float Top(Vector3 at) => Physics.Raycast(at + new Vector3(0, 8, 0), Vector3.down, out var hit, 16) ? hit.point.y : -100;
    }
}
