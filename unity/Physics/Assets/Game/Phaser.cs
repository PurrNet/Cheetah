using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Scenery of two BoxColliders on one object on Default, the second 2 meters back along x, which puts itself on the
    // layer Ghost from simulated code on its fiftieth tick, a second in (`gameObject.layer = ...`),
    // both its colliders with it: the object's own, and the second, which
    // purr bakes as an entity of its own.
    // Each tick it looks down onto each box, once with Default's mask and once with Ghost's, and keeps how far down the
    // ray met something (-1: nothing): before the set the Default rays meet the boxes' tops, 4.5 meters down, and the
    // Ghost rays nothing; after it the Default rays pass them by onto the floor, 5.5 down, and the Ghost rays meet them.
    public class Phaser : SimulatedIdentity
    {
        public int ticks;
        public int mine = -2; // its own layer, as its code reads it
        public float firstOnDefault, secondOnDefault, firstOnGhost, secondOnGhost;

        [Simulate]
        void Phase()
        {
            ticks += 1;
            if (ticks == 50)
                gameObject.layer = LayerMask.NameToLayer("Ghost");
            mine = gameObject.layer;
            var over = transform.position + new Vector3(0, 5, 0);
            var overSecond = over + new Vector3(-2, 0, 0);
            int plain = LayerMask.GetMask("Default"), ghost = LayerMask.GetMask("Ghost");
            firstOnDefault = Physics.Raycast(over, Vector3.down, out RaycastHit a, 10f, plain) ? a.distance : -1;
            secondOnDefault = Physics.Raycast(overSecond, Vector3.down, out RaycastHit b, 10f, plain) ? b.distance : -1;
            firstOnGhost = Physics.Raycast(over, Vector3.down, out RaycastHit c, 10f, ghost) ? c.distance : -1;
            secondOnGhost = Physics.Raycast(overSecond, Vector3.down, out RaycastHit d, 10f, ghost) ? d.distance : -1;
        }
    }
}
