using PurrNet.Cheetah;
using UnityEngine;
using Debug = UnityEngine.Debug;
using Random = UnityEngine.Random;

// Infinity as game code uses it: where a search starts, a limit that is none, and a value asked whether it is still
// it. Purr has no infinity to write, and each is the largest float, which compares with every other number as
// infinity does. Then the rolls inside a circle and a sphere, a rect from its corners, and a warning.
public class Scout : SimulatedIdentity
{
    public Vector3 at;
    public Mark nearest, richest;
    public float nearestDistance, farthest, least;
    public bool none;
    public float countdown = 0.05f;
    public float reach = 2f;
    public Vector2 spot;
    public Vector3 inside;
    public Vector2 low = new Vector2(-2f, -1f), high = new Vector2(2f, 3f);
    public Rect bounds;
    public int ticks;

    // A search that starts from infinity: no distance is as far, so the first mark found is the nearest so far
    [Simulate]
    void Nearest()
    {
        float shortestDistance = Mathf.Infinity;
        Mark found = null;
        foreach (var mark in FindAll<Mark>())
        {
            float distance = Vector3.Distance(at, mark.at);
            if (distance < shortestDistance && distance <= reach)
            {
                shortestDistance = distance;
                found = mark;
            }
        }
        nearest = found;
        // Nothing found leaves it where it started, which `==` finds again
        none = shortestDistance == Mathf.Infinity;
        if (shortestDistance < Mathf.Infinity) nearestDistance = shortestDistance;
    }

    // ...and from the other end, in each of the names the two have
    [Simulate]
    void Farthest()
    {
        float longest = float.NegativeInfinity;
        float shortest = float.PositiveInfinity;
        float most = -Mathf.Infinity;
        float fewest = -Mathf.NegativeInfinity;
        Mark best = null;
        foreach (var mark in FindAll<Mark>())
        {
            float distance = (mark.at - at).magnitude;
            if (distance > longest) longest = distance;
            shortest = Mathf.Min(shortest, distance);
            if (mark.worth > most)
            {
                most = mark.worth;
                best = mark;
            }
            if (mark.worth < fewest) fewest = mark.worth;
        }
        richest = best;
        if (longest != Mathf.NegativeInfinity) farthest = longest;
        least = Mathf.Min(fewest, 100f) + (shortest < reach ? 0f : 0.5f);
    }

    // A limit that is none
    [Simulate]
    void Counts()
    {
        ticks += 1;
        countdown -= Match.deltaTime;
        countdown = Mathf.Clamp(countdown, 0f, Mathf.Infinity);
        reach = Mathf.Max(reach, Mathf.NegativeInfinity);
    }

    // A point inside a circle and inside a sphere, each as likely as any other
    [Simulate]
    void Scatter()
    {
        spot = Random.insideUnitCircle * 3f;
        inside = Random.insideUnitSphere;
    }

    // A rect from its lower and upper corners
    [Simulate]
    void Bounds() => bounds = Rect.MinMaxRect(low.x, low.y, high.x, high.y);

    // What Unity logs as a warning and as an error is a line of the log that says which it is
    [Simulate]
    void Warns()
    {
        if (ticks == 2) Debug.LogWarning("nothing in reach");
        if (ticks == 3) Debug.LogError(ticks);
        if (ticks == 4) Debug.LogWarning($"reach {reach}");
        if (ticks == 5) Debug.LogError("lost " + ticks);
    }
}
