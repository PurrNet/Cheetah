// The NavMeshes baked in Unity, asked in simulated code: the path, the nearest ground and what stops a straight walk, over
// every area or some, for the project's first agent type and for another. Each call is a fact for the bake too
// (navigation.identities.json, "navigation"), with the agent type it names where the code says it.

using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public class Guard : SimulatedIdentity
{
    const string Big = "Large";
    const int Road = 1 << 3;

    public Vector3 goal;
    public string body = "Humanoid";
    public float speed = 3f;
    public bool stuck;
    public Vector3 ground;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Guard());

    [Simulate]
    void Walk()
    {
        var corners = new List<Vector3>();
        var status = Navigation.FindPath(transform.position, goal, corners);
        stuck = status != Navigation.PathStatus.Complete;
        if (corners.Count > 1)
            transform.position = Vector3.MoveTowards(transform.position, corners[1], speed * Match.deltaTime);
    }

    // Some areas alone, and what each says back
    [Simulate]
    void Ask()
    {
        var corners = new List<Vector3>();
        if (Navigation.FindPath(transform.position, goal, Road, corners) == Navigation.PathStatus.Invalid)
            return;
        if (Navigation.Nearest(goal, out Vector3 near))
            ground = near;
        Navigation.Nearest(goal, Road, out ground);
        if (Navigation.Raycast(transform.position, goal, out var stop) || Navigation.Raycast(transform.position, goal, ~Road, out stop))
            goal = stop;
    }

    // Another agent type's: named where it's asked, by a constant, kept, and one only the running game knows
    [Simulate]
    void Others()
    {
        var corners = new List<Vector3>();
        Navigation.For("Large").FindPath(transform.position, goal, corners);
        Navigation.For(Big).FindPath(transform.position, goal, Road, corners);
        var large = Navigation.For("Large");
        if (large.Nearest(goal, out Vector3 near) && !large.Raycast(transform.position, near, out _))
            ground = near;
        Navigation.For(body).Nearest(goal, Road, out ground);
    }

    // Named arguments, in an order of their own
    [Simulate]
    void Named()
    {
        var corners = new List<Vector3>();
        Navigation.FindPath(to: goal, from: transform.position, corners: corners, mask: Road);
        Navigation.For(agentType: "Large").Nearest(point: out ground, p: goal);
    }

    // The status alone, from a method simulated code calls, which needs nothing of its own
    static bool Reaches(Vector3 from, Vector3 to) => Navigation.FindPath(from, to, new List<Vector3>()) == Navigation.PathStatus.Complete;

    [Simulate]
    void Choose()
    {
        if (!Reaches(transform.position, goal))
            goal = transform.position;
    }

    // A NavMesh code made is asked with the same arguments
    [Simulate]
    void Own()
    {
        var made = Navigation.NavMesh.FromMesh(new Geometry.Mesh());
        if (made.FindPath(to: goal, from: transform.position, corners: new List<Vector3>()) == Navigation.PathStatus.Complete)
            made.Nearest(mask: Road, p: goal, point: out ground);
    }
}
