using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Puts its object on a layer as a Unity developer writes it (the Layers scene, made by Assets/Editor/LayersSetup.cs;
    // LayersTests.cs plays it). `gameObject.layer = ...` in tick `moveAt` puts it on Water, and
    // in tick `backAt` back on Default; `seen` is the layer the match's code reads, the tick after it is set.
    public class Layerer : SimulatedIdentity
    {
        public int moveAt;
        public int backAt;
        public int ticks;
        public int seen;

        [Simulate]
        void Count()
        {
            ticks++;
            seen = gameObject.layer;
            if (ticks == moveAt) gameObject.layer = LayerMask.NameToLayer("Water");
            if (ticks == backAt) gameObject.layer = 0;
        }
    }
}
