using PurrNet.Cheetah;

namespace Identities
{
    // Wired to the Siren's `onSounded` in the Inspector (Siren.cs; the Sirens scene): the match calls `Heard`, once for
    // each sound, handed the count the raise was, and its fields are the match's
    public class Warden : SimulatedIdentity
    {
        public int heard;
        public int last;

        public void Heard(int count)
        {
            heard++;
            last = count;
        }
    }
}
