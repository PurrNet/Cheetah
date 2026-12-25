using PurrNet.Cheetah;

namespace Identities
{
    // What the plain C# of a class that comes and goes (Poisoned) saw, kept where the tests read it: the class
    // itself has no place of its own for it, its fields being the simulation's
    public static class Seen
    {
        public static int poisonedOn, poisonedOff, poisonedUpdates;
        public static Entity poisonedEntity; // The entity its OnEnable knew
        public static int healthAsPoisoned;  // Health.value as its OnEnable read it: -1 where it found no Health

        // Scene-object lifecycle counters for Spinner (start scene) and Lantern (dynamically loaded scene)
        public static int spinnerLocalSpawned, spinnerVerifiedSpawned, spinnerLocalShown;
        public static int lanternViewSpawned, lanternLocalSpawned, lanternVerifiedSpawned, lanternLocalShown;

        public static void Reset()
        {
            poisonedOn = poisonedOff = poisonedUpdates = 0;
            poisonedEntity = default;
            healthAsPoisoned = 0;
            spinnerLocalSpawned = spinnerVerifiedSpawned = spinnerLocalShown = 0;
            lanternViewSpawned = lanternLocalSpawned = lanternVerifiedSpawned = lanternLocalShown = 0;
        }
    }
}
