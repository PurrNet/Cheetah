using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Properties with code. `Broken` and `Plates` use the class's own fields: the simulation runs them (Wear, Mend)
    // and plain C# reads them, each from this frame's values. `Label` is plain C#'s alone, and `Shown` keeps a
    // [Local] field: this machine's, which plain C# may set.
    public class Armor : SimulatedIdentity
    {
        [SerializeField] int plates = 3;
        public int maxPlates = 5;
        public int worn, mended, brokenFor;

        [Local] public int shown;

        public bool Broken => plates <= 0;

        public int Plates
        {
            get { return plates; }
            private set { plates = Mathf.Clamp(value, 0, maxPlates); }
        }

        // Only plain C# reads it: the simulation has no word for it and needs none
        public string Label => plates + "/" + maxPlates;

        public int Shown
        {
            get => shown;
            set => shown = value * 2;
        }

        [Simulate]
        void Wear()
        {
            if (Broken) brokenFor += 1;
        }

        [Command]
        public void Hit(int by, [Sender] PlayerID sender = default)
        {
            Plates -= by;
            worn += 1;
        }

        [Command]
        public void Mend(int by, [Sender] PlayerID sender = default)
        {
            Plates += by;
            mended += 1;
        }
    }
}
