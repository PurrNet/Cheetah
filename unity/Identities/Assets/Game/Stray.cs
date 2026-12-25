using PurrNet.Cheetah;

namespace Identities
{
    // A reference the C# uses without testing it first, as Unity's would throw a NullReferenceException there: the
    // simulation goes on with zeros for a read and a change that does nothing, and the Console has the line as
    // an error once. `target` names a Fading until it destroys itself; `nobody` was never
    // set. The lines that test first say nothing.
    public class Stray : SimulatedIdentity
    {
        public Fading target;
        public Fading nobody;
        public int read = -1, quiet = -1, guarded = -1, ticks;

        [Simulate]
        void Pull()
        {
            ticks += 1;
            read = target.hits;
            nobody.hits += 1;
            if (target != null) quiet = target.hits;
            guarded = nobody?.hits ?? -1;
        }
    }
}
