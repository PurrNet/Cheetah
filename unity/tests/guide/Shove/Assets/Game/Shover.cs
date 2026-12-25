using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// A player: walks, dashes with Space, and shoves whoever it dashes into. Falling off costs half its coins.
public class Shover : SimulatedIdentity
{
    public PurrRigidbody rb;
    public float push = 40;
    public float dash = 9;
    public int coins;
    public int falls;
    public bool ready;
    public float dashLeft;
    public float dashWait;
    public Vector3 facing = Vector3.forward;
    public Vector3 spawnPoint;
    public PlayerID player;

    [Simulate, With<Owner>]
    void Control()
    {
        var way = new Vector3(Input.GetAxisRaw("Horizontal"), 0, Input.GetAxisRaw("Vertical"));
        if (way != Vector3.zero)
        {
            facing = way.normalized;
            rb.AddForce(facing * push, ForceMode.Acceleration);
        }

        dashLeft -= Match.deltaTime;
        dashWait -= Match.deltaTime;
        if (Input.GetKeyDown(KeyCode.Space) && dashWait <= 0)
        {
            rb.AddForce(facing * dash, ForceMode.VelocityChange);
            dashLeft = 0.3f;
            dashWait = 1;
        }
    }

    [Simulate]
    void Fall()
    {
        if (rb.position.y > -5) return;
        coins /= 2;
        falls++;
        Home();
    }

    public void Home()
    {
        rb.position = spawnPoint;
        rb.linearVelocity = Vector3.zero;
        dashLeft = 0;
    }

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        var other = collision.gameObject.GetComponent<Shover>();
        if (other == null || dashLeft <= 0) return;
        other.rb.AddForce((other.rb.position - rb.position).normalized * dash, ForceMode.VelocityChange);
        if (other.coins > 0)
        {
            other.coins--;
            coins++;
        }
        dashLeft = 0;
    }

    [Command, WithOwnership]
    public void Ready() => ready = true;
}
