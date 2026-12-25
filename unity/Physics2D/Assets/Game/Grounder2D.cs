using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A crate a meter across at rest on a floor of the Default layer, with a trigger on the Water layer (4) over its right
    // side, asking on its 10th tick the ground check of every 2D platformer tutorial and its family (unity-physics2d piece
    // 13: IsTouching, IsTouchingLayers and GetContacts of its PurrRigidbody2D, its Collider2D and Physics2D), of itself and of
    // the trigger, which it finds where it is, out of the crate. What each says is kept, for plain C# to read. Its twin
    // that UnityOnlyPhysics keeps Unity's asks the same in plain C# (Grounding2D).
    public class Grounder2D : SimulatedIdentity
    {
        public int ticks;
        public bool grounded, wet, nowhere, onFloor, triggerHasIt, triggerOnDefault;
        public int points, colliders, fitted, inTrigger;
        public Vector2 normal;

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            if (ticks != 10)
                return;
            var rb = GetComponent<PurrRigidbody2D>();
            var own = GetComponent<Collider2D>();
            var floor = Physics2D.OverlapPoint(rb.position + new Vector2(3, -1));
            var trigger = Physics2D.OverlapPoint(rb.position + new Vector2(0.55f, 0));
            grounded = rb.IsTouchingLayers(1);
            wet = rb.IsTouchingLayers(1 << 4);
            nowhere = own.IsTouchingLayers(1 << 8);
            onFloor = Physics2D.IsTouching(own, floor);
            var contacts = new ContactPoint2D[4];
            points = rb.GetContacts(contacts);
            normal = contacts[0].normal;
            var all = new List<Collider2D>();
            colliders = own.GetContacts(all);
            var one = new Collider2D[1];
            fitted = rb.GetContacts(one);
            triggerHasIt = trigger.IsTouching(own);
            triggerOnDefault = Physics2D.IsTouchingLayers(trigger, 1);
            var inside = new List<Collider2D>();
            inTrigger = Physics2D.GetContacts(trigger, inside);
        }
    }
}
