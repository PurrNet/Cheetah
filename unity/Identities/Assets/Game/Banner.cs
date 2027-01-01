using PurrNet;
using PurrNet.Cheetah;

namespace Identities
{
    // Left or right of the middle (the Hunts scene): who looks at its side predicts it
    public class Banner : SimulatedIdentity
    {
        public float side = 1;
        public int tick;

        [Simulate]
        void Stamp() => tick = Match.tick;
    }

    public static class Sides
    {
        [ShouldPredict]
        static bool IsOnTheirSide(Banner banner, PlayerID player) => PlayerCamera.Of(player).position.x * banner.side > 0;
    }
}
