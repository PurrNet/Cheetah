using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Reads what bodies of merged colliders weigh, and moves a lift of tiles, as its twin UnityBlocker2D does Unity's
    // (Assets/Editor/BlocksSetup2D.cs): each body's mass, how far its center of mass is from its position, and its inertia.
    public class Blocker2D : SimulatedIdentity
    {
        public GameObject tiles, boxes, outline, edge, lift;
        public int ticks;
        public Vector4 tilesWeight, boxesWeight, outlineWeight, edgeWeight;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 60)
                lift.GetComponent<PurrRigidbody2D>().linearVelocity = new Vector2(1, 0);
            if (ticks != 10)
                return;
            tilesWeight = Weight(tiles.GetComponent<PurrRigidbody2D>());
            boxesWeight = Weight(boxes.GetComponent<PurrRigidbody2D>());
            outlineWeight = Weight(outline.GetComponent<PurrRigidbody2D>());
            edgeWeight = Weight(edge.GetComponent<PurrRigidbody2D>());
        }

        static Vector4 Weight(PurrRigidbody2D body)
        {
            return new Vector4(body.mass, body.worldCenterOfMass.x - body.position.x, body.worldCenterOfMass.y - body.position.y, body.inertia);
        }
    }
}
