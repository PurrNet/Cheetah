using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Scenery with two BoxColliders on one object, the second 3 meters to the side, which purr bakes as an entity of its
    // own under the object's (a part of its body). Each tick it looks down onto its second box with Unity's Physics, in
    // simulated code: what the ray met is that second collider, whose object, as in Unity, is this one, so its
    // GetComponent finds this Pair and its gameObject is this one's.
    public class Pair : SimulatedIdentity
    {
        public int number = 7; // what the second box's GetComponent<Pair>() finds
        public int found = -1; // what the ray found of it: number, or -2 for no Pair
        public bool sameObject; // whether the second box's gameObject is this one

        [Simulate]
        void Look()
        {
            if (!Physics.Raycast(transform.position + new Vector3(3, 5, 0), Vector3.down, out RaycastHit hit, 10f))
                return;
            var pair = hit.collider.GetComponent<Pair>();
            found = pair != null ? pair.number : -2;
            sameObject = hit.collider.gameObject == gameObject;
        }
    }
}
