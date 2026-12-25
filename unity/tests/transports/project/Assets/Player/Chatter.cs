// A PurrNet component of the game's own on a simulated object, as a voice chat's or a text chat's is: RPCs between
// the server's and a client's, on the object the match shows on both. The match spawns none of it and PurrNet
// doesn't either: the package does, by hand. ManagerIdentitiesTests.cs.

using PurrNet;

namespace MatchTransportTests
{
    public class Chatter : NetworkBehaviour
    {
        public bool ball;                 // On a Ball the match spawns, and not on the scene's Launcher
        public int spawnedAsServer, spawnedAsClient, despawnedAsServer, despawnedAsClient;
        public string shouted;            // A client's: what its server's Shout said
        public string whispered;          // The server's: what a client's Whisper said, and whose it was
        public PlayerID whisperer;
        public string claimed;            // The server's: what its owner's Claim said
        public bool ownedAsSpawned;       // A client's: it had an owner as OnSpawned ran

        // Over every Ball of this Play: the whispers the server's heard, and the echoes a client's heard back
        public static int ballsWhispered, ballsEchoed;

        protected override void OnSpawned(bool asServer)
        {
            if (asServer) spawnedAsServer++;
            else
            {
                spawnedAsClient++;
                ownedAsSpawned = owner.HasValue;
            }
            // A ball lives under a second: its client's says so to the server's as it is spawned
            if (ball && !asServer && !isServer) Whisper("ball");
        }

        protected override void OnDespawned(bool asServer)
        {
            if (asServer) despawnedAsServer++;
            else despawnedAsClient++;
        }

        [ObserversRpc]
        public void Shout(string what)
        {
            shouted = what;
            if (ball) ballsEchoed++;
        }

        // The owner's alone: PurrNet refuses it from another player
        [ServerRpc]
        public void Claim(string what)
        {
            claimed = what;
        }

        [ServerRpc(requireOwnership: false)]
        public void Whisper(string what, RPCInfo info = default)
        {
            whispered = what;
            whisperer = info.sender;
            if (!ball) return;
            ballsWhispered++;
            Shout("echo");
        }
    }
}
