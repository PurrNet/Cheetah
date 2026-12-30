using UnityEngine;

public struct Feet
{
    public bool Direct(Vector3 p) => Physics.Raycast(p, Vector3.down, 1f);

    public bool ViaHelper(Vector3 p) => Helper.Raycast(p);

    // Through a function that asks nothing itself, and an extension method
    public bool Deep(Vector3 p) => Helper.Far(p);

    public float Step(float speed) => Helper.Scaled(speed);

    public int Others() => Helper.Count();

    // ...and through an interface, whose bodies reach one thing each
    public bool Sees(ILook look) => Helper.Ask(look);
}
