using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// One for the whole match: E ends the player's turn, which discards the hand, rests the player and starts the enemy's
// turn, which waits a little before it hits and guards
public class Turns : SimulatedIdentity
{
    public static Turns Instance;
    public Fighter player;
    public Fighter enemy;
    public Cards cards;
    public int turn;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        Instance = this;
    }

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.E))
            EndTurn();
    }

    [Command]
    public void EndTurn([Sender] PlayerID sender = default)
    {
        cards.DiscardAll();
        player.Rest();
        StartCoroutine(EnemyTurn());
    }

    IEnumerator EnemyTurn()
    {
        turn++;
        yield return new WaitForSeconds(0.5f);
        player.Hit(3);
        enemy.Guard(2);
    }
}
