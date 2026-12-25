using PurrNet.Cheetah;
using UnityEngine;

// Subscribes its own methods and other objects' to the enemy's events, and hits it each tick until it dies
public class TurnManager : SimulatedIdentity
{
    // Each method a raise calls adds its digit: the order they ran in
    public static int Order;
    // What a static method subscribed to `Combatant.AnyDied` adds up
    public static int Recorded;

    public Combatant enemy;
    public Watcher watcher;
    public Echo echo;
    public int phase;
    public int deaths;
    public int hurt;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        enemy.Died += Tally; // expect: PCS0938
        enemy.Died += watcher.Seen;
        enemy.Died += echo.Heard;
        enemy.Died += OnEnemyDied;
        // Twice is twice, and `-=` takes off the last of them
        enemy.Died += echo.Heard;
        enemy.Died -= echo.Heard;
        enemy.Hurt += OnHurt;
        Combatant.AnyDied += Counted;
        Combatant.AnyDied += Record;
    }

    [Simulate]
    void Hit()
    {
        if (enemy != null && enemy.hp > 0) // expect: PCS0902
            enemy.TakeDamage(3); // expect: PCS0904
    }

    void Tally(Combatant dead)
    {
        Order = Order * 10 + 1;
        deaths += 1;
    }

    // Takes the enemy's own method off while the raise goes on: C# raises to the list as it was when the raise began
    void OnEnemyDied(Combatant dead)
    {
        Order = Order * 10 + 2;
        phase = 2;
        enemy.Died -= enemy.OnOwnDeath; // expect: PCS0938
    }

    void OnHurt(int amount)
    {
        hurt += amount;
    }

    void Counted(int hits)
    {
        deaths += 10 * hits;
    }

    // Called for no object
    static void Record(int hits)
    {
        Recorded += hits;
        Order = Order * 10 + 5;
    }
}
