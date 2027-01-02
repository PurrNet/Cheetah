using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Spawns a doll in the Bodies2D scene (Assets/Editor/Bodies2DSetup.cs), beside the one placed there
    public class DollMaker2D : SimulatedIdentity
    {
        public GameObject dollPrefab;

        [On<Events.Spawned>]
        void OnSpawned() => Instantiate(dollPrefab, new Vector3(-16, 8, 0), Quaternion.identity);
    }
}
