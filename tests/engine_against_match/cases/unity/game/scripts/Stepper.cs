using PurrNet.Cheetah;
using UnityEngine;

public struct Stepped : IEvent { }

// Drives an animator by its parameters, and counts its clips' events
public class Stepper : SimulatedIdentity
{
    public int goAt = -1, againAt = -1, onAt = -1, offAt = -1, speedAt = -1;
    public float value, change, side, toSpeed = 2;
    public int ticks, steps;
    public bool passing;
    public float time;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        PurrAnimator anim = GetComponent<PurrAnimator>();
        time = anim.GetCurrentAnimatorStateInfo(0).normalizedTime;
        passing = anim.IsInTransition(0);
        anim.SetFloat("speed", value + change * ticks);
        anim.SetFloat("side", side);
        if (ticks == goAt || ticks == againAt) anim.SetTrigger("go");
        if (ticks == onAt) anim.SetBool("on", true);
        if (ticks == offAt) anim.SetBool("on", false);
        if (ticks == speedAt) anim.speed = toSpeed;
    }

    [On<Stepped>]
    void OnStepped() { steps++; }
}
