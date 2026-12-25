using PurrNet.Cheetah;
using UnityEngine;

// Flies straight until it meets something: a player or a target loses a point of health, a body is pushed, and the
// bullet is gone. A hit is found with a query (Physics.OverlapSphere) each tick.
public class Bullet : SimulatedIdentity
{
    public float speed = 16, radius = 0.3f, push = 3;
    public int life = 40;              // ticks
    public Entity shooter;

    [Simulate] public void OnTick()
    {
        transform.position += transform.forward * speed * Match.deltaTime;
        life--;
        if (life <= 0)
        {
            Destroy(gameObject);
            return;
        }
        foreach (var hit in Physics.OverlapSphere(transform.position, radius))
        {
            var player = hit.GetComponent<Player>();
            if (player != null && player.entity == shooter) continue;
            if (player != null) player.Send(new Damage { amount = 1, from = shooter });
            var target = hit.GetComponent<Target>();
            if (target != null) target.Send(new Damage { amount = 1, from = shooter });
            var body = hit.GetComponent<PurrRigidbody>();
            if (body != null) body.AddForce(transform.forward * push, ForceMode.Impulse);
            Destroy(gameObject);
            return;
        }
    }
}
