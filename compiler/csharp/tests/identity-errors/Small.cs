using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Debug = UnityEngine.Debug;
using Random = UnityEngine.Random;
using Time = UnityEngine.Time;

// What the small forms still refuse: a constructor that is more than
// fields set from what it is handed, a list parameter given another list, a lambda handed on by the simulation's
// code, a lambda that is a block of more than a `return`, and `SendMessage`, which is told the call to write.

public struct Shot
{
    public int power;
    public float spread;

    // It reads back what it set
    public Shot(int power) // expect: PCS0003
    {
        this.power = power;
        spread = this.power * 0.5f;
    }
}

public struct Burst
{
    public int count;
    public float wait;

    public Burst(int count) : this(count, 1f) { } // expect: PCS0003

    public Burst(int count, float wait)
    {
        this.count = count;
        this.wait = wait;
    }
}

public struct Timed
{
    public float at;

    public Timed(float delay) // expect: PCS0003
    {
        at = Match.time + delay;
    }
}

public struct Capped
{
    public int most;

    public Capped(int most) // expect: PCS0003
    {
        if (most < 0) most = 0;
        this.most = most;
    }
}

// Each of these is refused for a reason of its own
public struct Odd
{
    public int a;
    public float b;

    public Odd(int a, int again) { this.a = a; this.a = again; b = 0f; } // expect: PCS0003
    public Odd(Small owner) { a = 1; b = owner.Waited(); } // expect: PCS0003
    public Odd(int a, out int was) { this.a = a; b = 0f; was = a; } // expect: PCS0003
    public Odd(float scale, float by) { a = 2; b = a * scale * by; } // expect: PCS0003
    public Odd(int a, float b, int c) { this.a = a; this.b = b; c = 0; } // expect: PCS0003
}

// One of no parameters is empty, and the fields say what they start with
public struct Filled
{
    public int hp;
    public float speed;

    public Filled() { hp = 1; speed = 2.5f; } // expect: PCS0003
}

// A constructor changes nothing it is handed, through a method of it either
public struct Struck
{
    public int hp;

    public Struck(Small of) { hp = of.Strike(); } // expect: PCS0003
}

// A constructor that reads what it is handed is code, and a field's starting value isn't
public struct Seen
{
    public int hp;

    public Seen(Small of) { hp = of != null ? of.hp : -1; }
}

public class Small : SimulatedIdentity
{
    public int hp, total;
    public Odd odd;
    public Filled filled;
    public Seen seen = new Seen(null); // expect: PCS0109
    public List<int> scores = new List<int>();
    public Shot shot;
    public Burst burst;
    public Timed timed;
    public Capped capped;
    public Small other;

    // A list is the caller's own in C#: what the method is handed, it reads
    void Fill(List<int> into)
    {
        into = new List<int>(); // expect: PCS0015
        into.Add(1);
    }

    // ...and a parameter that names an object is what every read of it is written from
    int Read(Small target)
    {
        if (target == null) target = other; // expect: PCS0015
        return target != null ? target.hp : -1;
    }

    static int Apply(Func<int, int> change, int value) => change(value);

    public float Waited() => Match.time * hp;
    public int Strike() { hp -= 1; return hp; }
    void Stagger(int by) => hp -= by;
    public void Hurt(int by) => hp -= by;

    [Simulate]
    void Tick()
    {
        shot = new Shot(3); // expect: PCS0109
        burst = new Burst(2, 0.5f) { count = 4 }; // expect: PCS0109
        Fill(scores);
        total = Read(other);
        total += new Struck(other).hp; // expect: PCS0109
        Stagger(1);
        Hurt(1);
        // A method of Unity's kept as code: the simulation keeps a lambda that calls it
        total = Apply(Mathf.Abs, hp); // expect: PCS0583
        // What is asked twice may not roll
        hp = float.IsNaN(Random.value) ? 0 : 1; // expect: PCS0200
    }

    // A [View] is plain C#, where a lambda is C#'s own
    [View]
    void Show()
    {
        Debug.Log(Apply(x => { var y = x * 2; return y; }, hp));
    }
}
