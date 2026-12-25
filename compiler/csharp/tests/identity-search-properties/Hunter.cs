using PurrNet.Cheetah;
using UnityEngine;

public class Hunter : SimulatedIdentity
{
    public int seen;

    // How many there are, and the first one's hp: each a search of every Enemy
    int Count => FindObjectsOfType<Enemy>().Length;
    int FirstHp => FindObjectOfType<Enemy>() != null ? FindObjectOfType<Enemy>().hp : 0;

    // ...and the one it hands on, as a method
    Enemy Nearest() => FindObjectOfType<Enemy>();

    [Simulate]
    void Look()
    {
        seen += Count * 10 + FirstHp;
        var nearest = Nearest();
        if (nearest != null) seen += nearest.hp;
    }
}
