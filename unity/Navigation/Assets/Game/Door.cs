using PurrNet;
using PurrNet.Cheetah;
using UnityEngine.AI;

// A door with a NavMesh Obstacle whose Carve is ticked: while it's shut nobody gets past it
public class Door : SimulatedIdentity
{
    public NavMeshObstacle blocks;
    public bool open;

    [Command]
    public void Push([Sender] PlayerID sender = default)
    {
        open = !open;
        blocks.enabled = !open;
    }
}
