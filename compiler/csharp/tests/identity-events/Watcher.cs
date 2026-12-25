using PurrNet.Cheetah;
using UnityEngine;

// Destroyed before the enemy dies: its method isn't called
public class Watcher : SimulatedIdentity
{
    public int age;
    public int leaveAt;
    public int seen;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == leaveAt)
            Destroy(gameObject);
    }

    public void Seen(Combatant dead)
    {
        seen += 1;
        TurnManager.Order = TurnManager.Order * 10 + 3;
    }
}
