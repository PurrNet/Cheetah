using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // `null` as C# writes it, of a reference the scene sets: `?.`, `??` and `??=` ask whether the entity is there
    // now. `target` is the scene's Ember, which destroys itself half a second in; `spare` is the Patient, which stays;
    // `nobody` names nothing, ever.
    public class Seeker : SimulatedIdentity
    {
        public Health target, spare, nobody, filled;
        public int ticks;

        // While the target is there, and as each was at the last tick it was
        public int read = -5, readNobody = -5, eitherValue = -5, viaNobody = -5;
        public bool above, nothing, nobodyNothing;
        public int kept = -5, sure = -5;
        public int goneAt = -1, lastThere = -5;

        // ...and what each form gave in the last tick the target was there
        public int readThere = -5, eitherThere = -5, keptThere = -5;
        public bool aboveThere, nothingThere = true;
        int? best;

        [Simulate]
        void Seek()
        {
            ticks += 1;
            read = target?.value ?? -1;
            readNobody = nobody?.value ?? -1;
            above = target?.value > 10;
            nothing = target?.value == null;
            nobodyNothing = nobody?.value == null;

            Health either = target ?? spare;
            eitherValue = either != null ? either.value : -2;
            Health other = nobody ?? spare;
            viaNobody = other?.value ?? -3;

            int? found = target?.value;
            kept = found ?? -4;
            best ??= 7;
            sure = best ?? -6;

            // A reference filled once, from the first tick: it names the spare from then on
            filled ??= spare;

            if (target != null)
            {
                lastThere = target.value;
                readThere = read;
                eitherThere = eitherValue;
                keptThere = kept;
                aboveThere = above;
                nothingThere = nothing;
            }
            else if (goneAt < 0) goneAt = ticks;
        }
    }
}
