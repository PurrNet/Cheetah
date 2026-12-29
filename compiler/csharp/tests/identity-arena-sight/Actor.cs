using PurrNet.Cheetah;

namespace PredictionBench
{
    // One of the arena's actors, with its shots
    public class ArenaPawn : SimulatedIdentity
    {
        public int index;
        public ArenaActor actor;
        public ArenaShot shot0, shot1, shot2; // ArenaRules.Slots
        public VisibilityGroup seen;          // Who is sent it: Arena.Show

        [On<Events.EarlySpawned>]
        void OnEarlySpawned()
        {
            actor = ArenaRules.Born(index, Arena.Side);
            seen = Visibility.CreateGroup(Audience.None);
            AddComponent(new Visibility { group = seen });
        }
    }
}
