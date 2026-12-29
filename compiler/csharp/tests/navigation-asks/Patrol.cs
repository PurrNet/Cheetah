// Whose code asks the baked NavMeshes, as the facts tell the bake (navigation-asks.identities.expected, "navigation"): the
// class whose objects do, which a scene of the match has to have, and none for a function any code may call and for a class
// the game's code spawns itself.

using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public class Patrol : Walker
{
    public Vector3 ground;

    public void Stand()
    {
        // (a function in a method is the method's)
        bool Any(Vector3 at, out Vector3 found) => Navigation.Nearest(at, out found);
        if (Any(goal, out var near))
            ground = near;
    }

    static bool Sees(Vector3 from, Vector3 to) => !Navigation.Raycast(from, to, out _);

    public void Look()
    {
        if (Sees(transform.position, goal))
            ground = goal;
    }
}
