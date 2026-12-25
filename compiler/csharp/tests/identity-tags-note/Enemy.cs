using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Enemy : SimulatedIdentity
{
    public int health = 3;
    public int bossTicks;

    // system (mut Enemy enemy, World world): across threads
    [Simulate]
    public void OnTick()
    {
        if (CompareTag("Boss")) bossTicks++;              // world.Has<UnityEngine.Tags.Boss>(this)
        if (health > 0) health--;
        else if (tag != "Dead") gameObject.tag = "Dead";  // !world.Has<UnityEngine.Tags.Dead>(this), UnityEngine.SetTag.Dead(this);
    }
}
