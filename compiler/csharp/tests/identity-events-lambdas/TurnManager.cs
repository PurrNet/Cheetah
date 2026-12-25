using PurrNet.Cheetah;
using UnityEngine;

// Lambdas subscribed, as CardGame's TurnManager writes them
public class TurnManager : SimulatedIdentity
{
    public enum Phase { Setup, PlayerTurn, Defeat }

    public static int order;
    public static int defeats;
    public Combatant player, ally;
    public Phase phase;
    public int bonus = 1;
    public int total;
    public int losses;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        // Reaches only its class's members: a method of the class
        player.Died += c => SetPhase(Phase.Defeat); // expect: PCS0938
        // Takes a local, which nothing changes after: kept by value in the subscription
        int reward = 5 + bonus;
        player.Died += _ => { bonus += reward; order = order * 10 + 2; };
        // Takes a simulated object: kept as its entity, and its method called through it
        var friend = ally;
        player.Died += c => friend.Cheer(2); // expect: PCS0938
        Watch(player);
        Track(3);
        // Moves its own transform, which the raise hands it
        player.Hurt += left =>
        {
            if (left == 1)
                transform.position += Vector3.right;
        };
        // Hands its own component on to a helper, whose method sends its own entity an event: the raise hands the
        // helper the TurnManager's entity beside it
        player.Died += c => Rules.Announce(this);
    }

    public void Defeated()
    {
        entity.Send(new Lost());
    }

    [On<Lost>]
    void OnLost(Lost lost)
    {
        losses += 1;
    }

    // A lambda in a static method: a static method's case, with no object
    static void Watch(Combatant who)
    {
        who.Died += x => { defeats += 1; order = order * 10 + 4; }; // expect: PCS0938
    }

    // Takes a parameter, kept by value
    void Track(int weight)
    {
        player.Hurt += n => total += n * weight; // expect: PCS0938
    }

    void SetPhase(Phase next)
    {
        if (phase == next) return;
        phase = next;
        order = order * 10 + 1;
    }
}
