using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // As the Steward, in the way of most Unity managers: in `Awake`, which Unity runs before a match looks at the scene
    public class Janitor : SimulatedIdentity
    {
        public static Janitor Instance { get; private set; }

        public int ticks;
        public Drawer bucket; // Under it in its file, and so wherever it goes

        void Awake()
        {
            if (Instance != null && Instance != this)
            {
                Destroy(gameObject);
                return;
            }
            Instance = this;
            transform.SetParent(null);
            DontDestroyOnLoad(gameObject);
        }

        [Simulate]
        void Count() => ticks++;
    }
}
