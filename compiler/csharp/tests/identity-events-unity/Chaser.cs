using PurrNet.Cheetah;
using UnityEngine;

// On the Health's own object: listens to its own object's other script, as EnemyChaser does
public class Chaser : SimulatedIdentity
{
    public int died;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        GetComponent<Health>().onDeath.AddListener(OnDied);
    }

    // Moves its own transform: the raise hands it the Chaser's, as a call through a reference does
    void OnDied()
    {
        died += 1;
        Keeper.order = Keeper.order * 10 + 1;
        transform.position += Vector3.up;
    }
}
