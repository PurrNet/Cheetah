using UnityEngine;

namespace Yard2D
{
    // Blocker2D's twin in plain C#, of Unity's own physics.
    public class UnityBlocker2D : MonoBehaviour
    {
        public GameObject tiles, boxes, outline, edge, lift;
        public int ticks;
        public Vector4 tilesWeight, boxesWeight, outlineWeight, edgeWeight;

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 60)
                lift.GetComponent<Rigidbody2D>().linearVelocity = new Vector2(1, 0);
            if (ticks != 10)
                return;
            tilesWeight = Weight(tiles.GetComponent<Rigidbody2D>());
            boxesWeight = Weight(boxes.GetComponent<Rigidbody2D>());
            outlineWeight = Weight(outline.GetComponent<Rigidbody2D>());
            edgeWeight = Weight(edge.GetComponent<Rigidbody2D>());
        }

        static Vector4 Weight(Rigidbody2D body)
        {
            return new Vector4(body.mass, body.worldCenterOfMass.x - body.position.x, body.worldCenterOfMass.y - body.position.y, body.inertia);
        }
    }
}
