using UnityEngine;

namespace Identities
{
    // Plain C#, wired to the Siren's `onSounded` in the Inspector (Siren.cs; the Sirens scene): Unity's own listener,
    // called on this machine as the raise's shown line plays, handed the count the raise was
    public class SirenLight : MonoBehaviour
    {
        public int flashed;
        public int last;

        public void Flash(int count)
        {
            flashed++;
            last = count;
        }
    }
}
