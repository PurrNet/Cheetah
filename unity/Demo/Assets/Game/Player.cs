using PurrNet.Cheetah;
using UnityEngine;

// A player's body: its owner steers it with WASD or the arrows and fires with Space (or Fire1: left Ctrl, the left
// mouse button). Three hits take it down: a point for the shooter, and it is back in its corner.
public class Player : SimulatedIdentity
{
    public int hp = 3, score, number;
    public float speed = 6;
    public Bullet bulletPrefab;
    public Vector3 home;
    public int reload;                 // ticks until it can fire again

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned e)
    {
        hp = 3;
    }

    [Simulate, With<Owner>]
    void Steer()
    {
        var body = GetComponent<PurrRigidbody>();
        var move = new Vector3(Input.GetAxisRaw("Horizontal"), 0, Input.GetAxisRaw("Vertical"));
        body.linearVelocity = move.normalized * speed;
        if (move.sqrMagnitude > 0) body.rotation = Quaternion.LookRotation(move);
        if (reload > 0) reload--;
        if (reload == 0 && (Input.GetKey(KeyCode.Space) || Input.GetButton("Fire1")))
        {
            var bullet = Instantiate(bulletPrefab, transform.position + transform.forward * 0.9f, transform.rotation);
            bullet.shooter = entity;
            reload = 8;
        }
    }

    [On<Damage>]
    void Hurt(Damage d)
    {
        hp -= d.amount;
        if (hp > 0) return;
        d.from.Send(new Scored { points = 1 });
        hp = 3;
        GetComponent<PurrRigidbody>().position = home;
    }

    [On<Scored>] void Point(Scored s) { score += s.points; }

    // This machine, every frame: the body in its player's colour, paler on its last hit point
    [View]
    void Show()
    {
        var color = Colors.Of(number);
        GetComponent<Renderer>().material.color = hp > 1 ? color : Color.Lerp(color, Color.white, 0.6f);
    }
}

public static class Colors
{
    public static Color Of(int number)
    {
        switch (number % 4)
        {
            case 0: return new Color(0.2f, 0.5f, 1f);
            case 1: return new Color(1f, 0.35f, 0.25f);
            case 2: return new Color(0.3f, 0.85f, 0.35f);
            default: return new Color(1f, 0.8f, 0.2f);
        }
    }

    public static string Name(int number)
    {
        switch (number % 4)
        {
            case 0: return "Blue";
            case 1: return "Red";
            case 2: return "Green";
            default: return "Yellow";
        }
    }
}
