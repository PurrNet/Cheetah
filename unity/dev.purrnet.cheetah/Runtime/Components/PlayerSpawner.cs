// Spawns a prefab for each player who joins, as PurrNet's PlayerSpawner does, with its fields. Simulated as a game's
// own scripts are: this assembly isn't among the package's that hold no game code (GameCode.PackageAssemblies).
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Spawns the player prefab for each player who joins the match, and gives it to them. One who comes back to
    /// a body they still have goes on in it.</summary>
    [AddComponentMenu("PurrNet Cheetah/Player Spawner")]
    public class PlayerSpawner : SimulatedIdentity
    {
        /// <summary>Spawned for each player who joins, who then owns it. Needs a simulated script on it.</summary>
        [Tooltip("Spawned for each player who joins, who then owns it. Needs a simulated script on it.")]
        public GameObject playerPrefab;

        /// <summary>Where players appear, in turn. With none, they appear at the spawner.</summary>
        [Tooltip("Where players appear, in turn. With none, they appear at the spawner.")]
        public List<Transform> spawnPoints = new List<Transform>();

        /// <summary>Whether a player's object is destroyed when they leave the match.</summary>
        [Tooltip("Destroy a player's object when they leave the match.")]
        public bool despawnOnLeave = true;

        int next;
        Dictionary<PlayerID, GameObject> players = new Dictionary<PlayerID, GameObject>();

        [On<Events.PlayerJoined>]
        void Joined(Events.PlayerJoined e)
        {
            if (players.TryGetValue(e.player, out var last) && last != null)
            {
                if (e.rejoined) return; // They still have their body
                // It was somebody else's, who had their number before them, and isn't theirs to steer
                if (despawnOnLeave) Destroy(last);
                else last.GetComponent<SimulatedIdentity>().RemoveOwnership();
            }
            var at = transform;
            if (spawnPoints.Count > 0)
            {
                at = spawnPoints[next % spawnPoints.Count];
                next++;
            }
            var spawned = Instantiate(playerPrefab, at.position, at.rotation);
            spawned.GetComponent<SimulatedIdentity>().GiveOwnership(e.player);
            players[e.player] = spawned;
        }

        [On<Events.PlayerLeft>]
        void Left(Events.PlayerLeft e)
        {
            if (!despawnOnLeave || !players.TryGetValue(e.player, out var spawned)) return; // It is theirs still, should they come back
            players.Remove(e.player);
            if (spawned != null) Destroy(spawned);
        }
    }
}
