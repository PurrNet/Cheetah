// The ground check of every 2D platformer tutorial and its family, asked of a crate at rest on a floor on the Default
// layer, with a trigger on the Water layer (4) over its right side, on its tenth tick, of the world the ninth's step
// left. As Unity's 2D answers (measured): a trigger counts, from either side and by its
// layer; GetContacts' points are only where solids touch, the floor's two corners under the crate, whose normal points
// into the crate (up); its colliders are each once, the floor and the trigger, an array filled up to its length. An
// argument may be named, in any order.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Grounder : SimulatedIdentity
{
    public int ticks;
    public bool grounded, wet, anything, nowhere;
    public bool onFloor, colliderOnFloor, askedOnFloor, askedWet;
    public int points, listedPoints, fitted, colliders;
    public Vector2 normal;
    public bool floorFirst;

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 10)
            return;
        var rb = GetComponent<PurrRigidbody2D>();
        var own = GetComponent<Collider2D>();
        var floor = Physics2D.OverlapPoint(new Vector2(3, -0.5f));
        grounded = rb.IsTouchingLayers(1);
        wet = rb.IsTouchingLayers(1 << 4);
        anything = rb.IsTouchingLayers();
        nowhere = rb.IsTouchingLayers(layerMask: 1 << 8);
        onFloor = rb.IsTouching(floor);
        colliderOnFloor = own.IsTouching(floor);
        askedOnFloor = Physics2D.IsTouching(collider2: floor, collider1: own);
        askedWet = Physics2D.IsTouchingLayers(own, 1 << 4);
        var contacts = new ContactPoint2D[4];
        points = rb.GetContacts(contacts);
        normal = contacts[0].normal;
        floorFirst = contacts[0].collider == floor && contacts[0].otherCollider == own;
        var listed = new List<ContactPoint2D>();
        listedPoints = rb.GetContacts(listed);
        var one = new Collider2D[1];
        fitted = own.GetContacts(one);
        var all = new List<Collider2D>();
        colliders = rb.GetContacts(all);
    }
}
