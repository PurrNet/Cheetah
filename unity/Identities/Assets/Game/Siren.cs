using PurrNet.Cheetah;
using UnityEngine.Events;

namespace Identities
{
    // A UnityEvent the Inspector wires listeners to (the Sirens scene, made by Assets/Editor/SirensSetup.cs; SirensTests.cs
    // plays it). The Siren sounds in each 30th tick:
    // `onSounded.Invoke(sounded)` calls the Warden's `Heard`, which the Inspector wired, inside the tick (the build
    // compiled the pair, Assets/Game/PurrListeners.g.cs), and is a shown line for the SirenLight's `Flash`, which the
    // Inspector wired too and stays Unity's.
    public partial class Siren : SimulatedIdentity
    {
        public int ticks;
        public int sounded;
        public UnityEvent<int> onSounded;

        [Simulate]
        void Count()
        {
            ticks++;
            if (ticks % 30 == 0)
            {
                sounded++;
                onSounded.Invoke(sounded);
            }
        }
    }
}
