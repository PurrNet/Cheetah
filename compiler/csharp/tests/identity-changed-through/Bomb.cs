using PurrNet.Cheetah;
using UnityEngine;

public class Bomb : SimulatedIdentity
{
    public Bomber ownerPlayer;
    public int fuse = 3;

    [Simulate]
    void Burn()
    {
        fuse -= 1;
        if (fuse > 0)
            return;
        ownerPlayer.activeBombs -= 1; // expect: PCS0938
        ownerPlayer.score++;
        Destroy(gameObject);
    }
}
