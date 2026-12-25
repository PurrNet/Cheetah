using PurrNet.Cheetah;
using UnityEngine;

namespace Arena
{
    // Spawns a body for each player who joins and removes it when they leave
    public class Spawner : SimulatedIdentity
    {
        public Player playerPrefab;
        public Vector3[] spawnPoints = { new Vector3(-7, 1, -7), new Vector3(7, 1, 7), new Vector3(-7, 1, 7), new Vector3(7, 1, -7) };
        public int joined;

        [On<Events.PlayerJoined>]
        void Join(Events.PlayerJoined e)
        {
            foreach (var theirs in FindAll<Player>())
                if (theirs.player == e.player) return; // They came back, and still have it

            var point = spawnPoints[joined % spawnPoints.Length];
            var body = Instantiate(playerPrefab, point, Quaternion.identity);
            body.player = e.player;
            body.color = joined % 4;
            body.GiveOwnership(e.player); // their keys move it from now on
            joined++;
        }

        [On<Events.PlayerLeft>]
        void Leave(Events.PlayerLeft e)
        {
            foreach (var body in FindAll<Player>())
                if (body.player == e.player) Destroy(body.gameObject);
        }
    }
}
