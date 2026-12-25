// Typed as Unity's own, its facts and Purr (Library/Purr/csharp/Refs.identities.json, Refs.purr) written by hand, as
// ../../../project/Assets/Refs/Links.cs says: `target` and `others` are of Game.Enemy, `buddy` of Game.Sidekick, and
// `spawns` is set to a prefab in the Inspector where the code reads the field as an entity (it hands it to no
// Instantiate, which would make it a prefab's field: its facts' kind "prefab", its value the prefab's name).

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Game
{
    public class Spawner : SimulatedIdentity
    {
        public MonoBehaviour target;
        public List<MonoBehaviour> others;
        public MonoBehaviour buddy;
        public GameObject home;
        public GameObject spawns;
    }
}
