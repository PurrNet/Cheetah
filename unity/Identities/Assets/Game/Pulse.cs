using UnityEngine;

namespace Identities
{
    // Plain C#: counts the frames Unity runs its Update in, which it doesn't while the object is off (the Naps scene's
    // Napper and Sleeper each have one; NapsTests.cs).
    public class Pulse : MonoBehaviour
    {
        public int frames;

        void Update() => frames += 1;
    }
}
