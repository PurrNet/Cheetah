using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A View that turns another entity's object off, as a Unity developer writes one (the Shades scene, made by
    // Assets/Editor/ShadesSetup.cs; ShadesTests.cs plays it). `lamp` is a GameObject field
    // only the View names, so it stays Unity's object, and the Inspector set it to the Lamp, an entity's. The View turns
    // it off once the match is past its 30th tick and again past its 60th: the match decides whether an entity's object
    // is active, so the runner turns it back each time, and says so once.
    public class Shade : SimulatedIdentity
    {
        public GameObject lamp;
        public int ticks;
        [Local] public int turns;

        [Simulate]
        void Count() => ticks++;

        [View]
        void Dim()
        {
            if (turns == 0 && ticks > 30 || turns == 1 && ticks > 60)
            {
                turns += 1;
                lamp.SetActive(false);
            }
        }
    }
}
