using System;
using PurrNet.Cheetah;
using UnityEngine;

namespace Shown
{
    // Many at once, for what a frame's shown lines cost (the Gauge prefab, which a Flood makes by the thousand): a C#
    // event raised from two fields, which is kept true, one of them a float that moves every frame while the gauge
    // fills (its Dial listens: Dial.cs), and a View, which every gauge reaches in the same tick.
    public partial class Gauge : SimulatedIdentity
    {
        public float charge;
        public int limit = 60;
        public int level;
        public Dial dial;
        public event Action<float, int> Leveled;

        [Simulate]
        void Fill()
        {
            if (level < limit)
            {
                level += 1;
                charge += Match.deltaTime;
                if (level == limit) View(() => dial.Ring(level));
            }
            Leveled?.Invoke(charge, limit);
        }

        // Emptied, to fill again to another limit
        [On<Emptied>]
        void OnEmptied(Emptied emptied)
        {
            level = 0;
            charge = 0;
            limit = emptied.limit;
        }
    }
}
