// The classes of this folder (assembly Refs) hold references to other objects, which the lowering doesn't write as
// the simulation's yet (a field of another identity's type is refused, PCS0502, and one of Unity's own type is
// Unity's alone). So their fields are typed here as Unity's own, which is how Unity saved the prefabs and the scene,
// and their facts and Purr (Library/Purr/csharp/Refs.identities.json, Refs.purr) are written by hand, as the lowering
// is to write them once a field of an identity's type is a reference: `otherComponent` a Health, `target` an Enemy.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Game
{
    public class Links : SimulatedIdentity
    {
        public GameObject childObject;
        public UnityEngine.Transform aTransform;
        public MonoBehaviour otherComponent;
        public List<GameObject> objects;
        public GameObject nullObject;
    }
}
