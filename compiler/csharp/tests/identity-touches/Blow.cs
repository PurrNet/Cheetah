using UnityEngine;

// What a landing was like, kept by a struct: it runs for no object of its own, and is handed the one the Collision is of
public struct Blow
{
    public float up;
    public int points;

    public void Take(Collision collision)
    {
        up = collision.relativeVelocity.y;
        points = collision.contacts.Length;
    }
}
