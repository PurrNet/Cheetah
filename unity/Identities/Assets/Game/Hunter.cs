using PurrNet;
using PurrNet.Cheetah;

namespace Identities
{
    // Only the machine of the player it goes after predicts it (the Hunts scene; ShouldPredictTests.cs plays it).
    // `tick` is the last one it ran in: on a client, one that is predicted is ahead of one that isn't
    public class Hunter : SimulatedIdentity
    {
        public int seat; // Whom it goes after: the first player who joins, or a later one
        public int joined;
        public PlayerID target;
        public int tick;

        [ShouldPredict]
        bool ChasesMe(PlayerID player) => target == player;

        [On<Events.PlayerJoined>]
        void Joined(Events.PlayerJoined e)
        {
            if (joined == seat) target = e.player;
            joined += 1;
        }

        [Simulate]
        void Stamp() => tick = Match.tick;
    }
}
