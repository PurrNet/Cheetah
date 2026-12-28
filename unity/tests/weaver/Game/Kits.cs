// The fixture's modules, structs scripts share: a generic one's fields are shown as any struct's are, each `T` what the
// field has it as, and a field typed SimulatedIdentity itself is whatever simulated class is on the object that shows the
// entity.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public struct Slot<T> where T : struct
    {
        public T value;
        public int sets;
    }

    public struct Leash
    {
        public SimulatedIdentity last;
        public Slot<float> pull;
    }

    public class Kit : SimulatedIdentity
    {
        public Slot<int> bone;
        public Slot<Vector3> nose;
        public Leash leash;
        public SimulatedIdentity near;
        public List<SimulatedIdentity> met;
        public List<Slot<int>> bones;
        public float seen;

        // What the caller sends is an object of any simulated class: the entity it shows
        [Command, WithOwnership]
        public void Leashed(SimulatedIdentity to)
        {
            near = to;
        }

        // Plain C#: a HUD reads what the modules hold
        void Update()
        {
            seen = bone.value + nose.value.y + leash.pull.value + (near != null ? 1000 : 0) + (leash.last != null ? 100 : 0);
            if (met != null) seen += met.Count;
            if (bones != null)
                foreach (var one in bones) seen += one.value;
        }
    }
}
