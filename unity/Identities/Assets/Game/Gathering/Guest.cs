using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // One whose object is on another layer than Default (its prefab is on Water), and which has a player's id
    public class Guest : SimulatedIdentity
    {
        public int number;
        public PlayerID host;
        public bool walking;

        [Simulate]
        void Wander()
        {
            if (walking) transform.position += new Vector3(0, 0, 0.01f);
        }
    }
}
