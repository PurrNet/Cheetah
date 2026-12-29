using PurrNet.Cheetah;
using UnityEngine;

// What holds the managers in the scene (objects.tprefab), and goes with it. It makes one more of a prefab while the game
// plays, under itself, which comes out from under it as the ones in the scene did
public class Staff : SimulatedIdentity
{
    public GameObject hires;
    public int here;

    [Simulate]
    void Tick()
    {
        here++;
        if (here == 2 && hires != null) Instantiate(hires, transform);
    }
}
