// A door, as a NavMesh Obstacle with Carve ticked: turned on and off with it, by a command and by a tick. And every member of
// an obstacle, read and set.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Door : SimulatedIdentity
{
    NavMeshObstacle blocks;
    public bool open;
    public bool slams, tunes, asks;

    public Vector3 middle, wide, goes;
    public float around, tall, far, still;
    public bool cuts, waits, round;
    public NavMeshObstacleShape kind;
    [Local] public bool shown, holds;
    [Local] public Vector3 drawn;
    [Local] public NavMeshObstacleShape draws;

    void Awake() => blocks = GetComponent<NavMeshObstacle>();

    [Command, WithOwnership]
    public void Turn()
    {
        open = !open;
        blocks.enabled = !open;
    }

    [Simulate]
    void Slams()
    {
        if (!slams)
            return;
        slams = false;
        open = !blocks.enabled;
        if (open)
            blocks.enabled = true;
        open = false;
    }

    // What it can be asked
    [Simulate]
    void Ask(NavMeshObstacle obstacle)
    {
        if (!asks)
            return;
        middle = obstacle.center;
        wide = obstacle.size;
        around = obstacle.radius;
        tall = obstacle.height;
        cuts = obstacle.carving;
        waits = obstacle.carveOnlyStationary;
        far = obstacle.carvingMoveThreshold;
        still = obstacle.carvingTimeToStationary;
        goes = obstacle.velocity;
        kind = obstacle.shape;
        round = obstacle.shape == NavMeshObstacleShape.Capsule;
    }

    // ...and told
    [Simulate]
    void Tune()
    {
        if (!tunes)
            return;
        tunes = false;
        var obstacle = GetComponent<NavMeshObstacle>();
        obstacle.shape = kind;
        obstacle.shape = NavMeshObstacleShape.Box;
        obstacle.shape = round ? NavMeshObstacleShape.Capsule : NavMeshObstacleShape.Box;
        obstacle.center = Vector3.up;
        obstacle.center += Vector3.right;
        obstacle.size = new Vector3(2, 3, 0.5f);
        obstacle.size *= 2;
        obstacle.radius = 0.25f;
        obstacle.radius += 0.25f;
        obstacle.radius++;
        obstacle.height = obstacle.radius * 4;
        obstacle.height -= 1;
        obstacle.carving = !obstacle.carving;
        obstacle.carveOnlyStationary = false;
        obstacle.carvingMoveThreshold = 0.5f;
        obstacle.carvingTimeToStationary *= 2;
    }

    [View]
    void Shows(NavMeshObstacle obstacle)
    {
        shown = obstacle.enabled;
        holds = obstacle.carving && obstacle.carveOnlyStationary;
        drawn = obstacle.size;
        draws = obstacle.shape;
    }
}
