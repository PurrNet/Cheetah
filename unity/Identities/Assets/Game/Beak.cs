using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A part of the Chick prefab, under its root, whose fields name that root: by its class and by its GameObject.
    // In the prefab's file Unity saves both as the root's object; in the simulation each made chick's beak names
    // its own chick, and a scene's chick's beak the scene's.
    public class Beak : SimulatedIdentity
    {
        public new Chick owner;
        public GameObject body;
        public int pecks;   // Every tick it has an owner, which it pecks once
        public int same;    // ...and every tick both fields name one object

        [Simulate]
        void Peck()
        {
            if (owner == null) return;
            pecks += 1;
            owner.pecked += 1;
            if (body == owner.gameObject) same += 1;
        }
    }
}
