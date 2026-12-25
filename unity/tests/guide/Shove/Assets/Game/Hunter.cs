using PurrNet.Cheetah;
using UnityEngine;

// The bot: goes after whoever has the most coins, and throws them into the air
public class Hunter : SimulatedIdentity
{
    public PurrRigidbody rb;
    public Round round;
    public float speed = 3;
    public int hits;

    [Simulate]
    void Chase()
    {
        if (round.state != RoundState.Playing) return;
        Shover target = null;
        foreach (var one in FindAll<Shover>())
            if (target == null || one.coins > target.coins) target = one;
        if (target == null) return;
        var way = target.transform.position - transform.position;
        way.y = 0;
        rb.linearVelocity = way.normalized * speed;
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        if (round.state != RoundState.Playing) return;
        var who = collision.gameObject.GetComponent<Shover>();
        if (who == null) return;
        hits++;
        who.rb.AddForce(Vector3.up * 6, ForceMode.VelocityChange);
    }
}
