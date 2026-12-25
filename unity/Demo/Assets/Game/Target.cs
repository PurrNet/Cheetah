using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A target that slides back and forth: three hits take it down, a point for the shooter, and it comes back three
// seconds later where it began.
public class Target : SimulatedIdentity
{
    public int hp = 3;
    public float sway = 2, pace = 1;
    public bool down;
    public Vector3 home;
    public float clock;

    [On<Events.EarlySpawned>] void Setup(Events.EarlySpawned e) { home = transform.position; }

    [Simulate]
    void Slide()
    {
        if (down) return;
        clock += Match.deltaTime;
        transform.position = home + Vector3.right * Mathf.Sin(clock * pace) * sway;
    }

    [On<Damage>]
    void Hurt(Damage d)
    {
        if (down) return;
        hp -= d.amount;
        if (hp > 0) return;
        d.from.Send(new Scored { points = 1 });
        StartCoroutine(Fall());
    }

    IEnumerator Fall()
    {
        down = true;
        transform.position = home + Vector3.down * 5;   // under the floor, out of sight
        yield return new WaitForSeconds(3);
        Rise();
    }

    void Rise()
    {
        down = false;
        hp = 3;
        clock = 0;
        transform.position = home;
    }

    // This machine, every frame: white when whole, then orange, then red as it is hit
    [View]
    void Show()
    {
        GetComponent<Renderer>().material.color = hp >= 3 ? new Color(0.95f, 0.95f, 0.95f) : hp == 2 ? new Color(1f, 0.7f, 0.3f) : new Color(1f, 0.3f, 0.2f);
    }
}
