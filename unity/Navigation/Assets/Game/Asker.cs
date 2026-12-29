using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Asks the baked NavMeshes its questions once the match has the island, and keeps the answers for the tests
public class Asker : SimulatedIdentity
{
    public const int Mud = 1 << 3;

    public Island islandPrefab;
    public Vector3 islandAt;
    public float islandTurned;
    public List<Vector3> from = new List<Vector3>(), to = new List<Vector3>();

    public bool answered;
    // An answer each question: as any agent of the first type walks, one kept out of the mud, and a Large one. Every
    // path's corners are in one list, and where each ends in it
    public List<int> statuses = new List<int>(), dryStatuses = new List<int>(), largeStatuses = new List<int>();
    public List<Vector3> corners = new List<Vector3>(), dryCorners = new List<Vector3>(), largeCorners = new List<Vector3>();
    public List<int> ends = new List<int>(), dryEnds = new List<int>(), largeEnds = new List<int>();
    public List<bool> blocked = new List<bool>();
    public List<Vector3> stops = new List<Vector3>(), nearest = new List<Vector3>();
    public bool found;
    public int onIsland;
    public List<Vector3> islandCorners = new List<Vector3>();
    public int rewind; // The match's Max rewind in milliseconds, which Project Settings has (Game.cs). A float is shown smoothed

    [On<Events.Spawned>]
    void Begin()
    {
        if (islandPrefab != null) Instantiate(islandPrefab, islandAt, Quaternion.Euler(0, islandTurned, 0));
    }

    static void Keep(List<Vector3> path, List<Vector3> all, List<int> ends)
    {
        foreach (var corner in path) all.Add(corner);
        ends.Add(all.Count);
    }

    [Simulate]
    void Answer(in PurrNet.Cheetah.Builtins.Time time)
    {
        if (answered) return;
        answered = true;
        rewind = (int)(time.maxRewind * 1000);
        var path = new List<Vector3>();
        var large = Navigation.For("Large");
        for (var i = 0; i < from.Count; i++)
        {
            statuses.Add((int)Navigation.FindPath(from[i], to[i], path));
            Keep(path, corners, ends);
            dryStatuses.Add((int)Navigation.FindPath(from[i], to[i], ~Mud, path));
            Keep(path, dryCorners, dryEnds);
            largeStatuses.Add((int)large.FindPath(from[i], to[i], path));
            Keep(path, largeCorners, largeEnds);
            blocked.Add(Navigation.Raycast(from[i], to[i], out Vector3 stop));
            stops.Add(stop);
            found = Navigation.Nearest(to[i] + Vector3.up, out Vector3 ground);
            nearest.Add(ground);
        }
        // Across the island the match spawned, and the walkable ground of a place off its edge
        if (islandPrefab != null)
            onIsland = (int)Navigation.FindPath(islandAt + new Vector3(-3, 0, 0), islandAt + new Vector3(3, 0, 0), islandCorners);
    }
}
