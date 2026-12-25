using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Unity's layers in simulated code. The Spotter is on the layer Ghost,
    // 8, which the project's Tags and Layers names and its Layer Collision Matrix keeps from Default (Assets/Editor/
    // Setup.cs), and its LayerMask is set in the Inspector to Ghost alone. Each tick it looks down with that mask, which
    // passes the floor by and meets the ghost ball, and keeps what the layers come to: the numbers purr declared from the
    // project's settings, its own layer and the layer of what it met.
    public class Spotter : SimulatedIdentity
    {
        public LayerMask ghosts; // Ghost alone, as the Inspector has it
        public int ghostLayer = -2; // LayerMask.NameToLayer("Ghost")
        public int ghostMask; // LayerMask.GetMask("Ghost")
        public int mine = -2; // its own layer
        public int metLayer = -2; // the layer of what its ray met
        public bool passes; // whether Default and Ghost pass each other by
        public bool sees;
        public float below; // how far down what it met is

        [Simulate]
        void Look()
        {
            ghostLayer = LayerMask.NameToLayer("Ghost");
            ghostMask = LayerMask.GetMask("Ghost");
            mine = gameObject.layer;
            passes = Physics.GetIgnoreLayerCollision(LayerMask.NameToLayer("Default"), ghostLayer);
            sees = Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 40f, ghosts);
            if (sees)
            {
                metLayer = hit.collider.gameObject.layer;
                below = hit.distance;
            }
        }
    }
}
