// An entity of a class and no prefab, which the Crowd hangs, lights and puts out, and only a view rule shows
// (CrowdTests, AnEntityIsShownByTheRuleItMatchesNow)

using PurrNet.Cheetah;

namespace Identities
{
    public struct Hung : IComponent
    {
        public int number;
    }

    public struct Lit : IComponent
    {
        public int watts;
    }

    public class Lamp : SimulatedIdentity
    {
        public int number;
        public bool burns;

        // Its own to add and take away: a component given to any entity from outside multiplies what an entity can be
        [Simulate]
        void Burn()
        {
            if (burns == HasComponent<Lit>()) return;
            if (burns) AddComponent(new Lit { watts = 40 });
            else RemoveComponent<Lit>();
        }
    }
}
