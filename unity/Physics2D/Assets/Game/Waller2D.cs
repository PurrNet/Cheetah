using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Spawns levels of tiles in the Walls2D scene (Assets/Editor/WallsSetup2D.cs), each a prefab whose TilemapCollider2D or
    // CompositeCollider2D a crate then falls onto
    public class Waller2D : SimulatedIdentity
    {
        public GameObject wallPrefab, roomPrefab, mergedPrefab;

        [On<Events.Spawned>]
        void OnSpawned()
        {
            Instantiate(wallPrefab, new Vector3(120, 0, 0), Quaternion.identity);
            Instantiate(roomPrefab, new Vector3(160, 0, 0), Quaternion.identity);
            Instantiate(mergedPrefab, new Vector3(200, 0, 0), Quaternion.identity);
        }
    }
}
