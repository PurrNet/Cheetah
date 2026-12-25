using PurrNet.Cheetah;
using UnityEngine;

public class Climber : SimulatedIdentity
{
    public int lives = 3;

    [Simulate] public void OnTick()
    {
        if (transform.position.y < -10f)
        {
            lives--;
            Beacon.SendBack(gameObject);
            Beacon.Stop(this);
        }
    }
}
