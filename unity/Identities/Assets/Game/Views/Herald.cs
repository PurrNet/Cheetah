// An [On, Local] that hears one of Purr's own events, PlayerJoined: the lowering writes an [Embed] tap of it,
// so the embed hands Unity what this machine hears of it, as it hands the game's own
// events. Its [Local] field is the object's: the match never reads it. The event is sent to the world, so every
// object of the class hears it: the Views scene has two (Assets/Editor/ViewsSetup.cs), and
// Assets/Tests/Play/ViewsTests.cs waits for this machine's player to join.

using PurrNet;
using PurrNet.Cheetah;

namespace Views
{
    public class Herald : SimulatedIdentity
    {
        [Local] public int welcomed;
        [Local] public int localSpawned;
        [Local] public int verifiedSpawned;

        public PlayerID[] players = new PlayerID[2];
        public bool[] claimed = new bool[2];
        public bool claimSeen, playerSeen;

        [On<Events.PlayerJoined>]
        void Claim(Events.PlayerJoined e)
        {
            players[0] = e.player;
            claimed[0] = true;
        }

        [Simulate]
        void Assign()
        {
            claimSeen = claimed.Length == 2 && claimed[0] && !claimed[1];
            playerSeen = players.Length == 2 && players[0] != default && players[1] == default;
            if (claimSeen && playerSeen && owner != players[0]) GiveOwnership(players[0]);
        }

        [On<Events.PlayerJoined>, Local] void Welcome(Events.PlayerJoined e) => welcomed++;
        [On<Events.Spawned>, Local] void OnLocalSpawned() => localSpawned++;
        [On<Events.Spawned>, Local, Verified] void OnVerifiedSpawned() => verifiedSpawned++;
    }
}
