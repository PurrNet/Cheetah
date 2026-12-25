using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Debug = UnityEngine.Debug;

// The small forms a Unity script has: a parameter the code assigns
// to, a struct with a constructor, a lambda that is a block of one `return`, an infinity that is kept and worked on,
// and a log line written with a format. An enum and a struct beside the script class in its file are the game's
// data, as Unity has them.
public enum Mood { Calm, Angry }

[Serializable]
public struct Wave
{
    public int count;
    public float delay;
    public Mood mood;

    // A constructor that sets fields from what it is given is a function that makes the value
    public Wave(int count, float delay)
    {
        this.count = count;
        this.delay = delay;
        mood = count > 3 ? Mood.Angry : Mood.Calm;
    }

    public Wave(int count) => (this.count, delay, mood) = (count, 0f, Mood.Calm);
}

[Serializable]
public struct Reload
{
    public Wave wave;
    public float share, twice;
    public int left;

    public Reload(Wave wave, float of, int left = 6)
    {
        this.wave = wave;
        share = of / 2;
        twice = of * 2;
        this.left = left - 1;
    }
}

public class Camp : SimulatedIdentity
{
    public int hp = 20, armor = 2;
    public int ticks, hurt, hurtLess, wrapped, total;
    public Wave wave, next, single;
    // A field's default made by a constructor
    public Wave first = new Wave(4, 0.25f), named = new(delay: 2, count: 1 + 1);
    public Reload reload = new Reload(new Wave(9), 5), quick = new Reload(new Wave(1, 1f), 2.5f, left: 3 + 1);
    public float best = Mathf.Infinity, lowest = Mathf.NegativeInfinity, doubled, halved;
    public bool stillFar, isFar, isLow, pastFar, noLongerFar, noNumber;
    public Vector3 flat;

    // A parameter the code assigns to is a local that starts as what was passed
    int Hurt(int amount)
    {
        amount -= armor;
        if (amount < 0) amount = 0;
        hp -= amount;
        return amount;
    }

    static float Wrap(float angle)
    {
        while (angle > 180f) angle -= 360f;
        while (angle < -180f) angle += 360f;
        return angle;
    }

    // ...a part of a struct too, and the caller's stays as it was
    static Vector3 Flat(Vector3 v)
    {
        v.y = 0;
        return v;
    }

    static int Apply(Func<int, int> change, int value) => change(value);

    // A lambda that is a block of one `return` is its expression. A function as a value is this machine's, so
    // it is a view that hands one on
    [View]
    void Show()
    {
        Debug.Log(Apply(x => { return x * 2 + 1; }, ticks));
    }

    [Simulate]
    void Tick()
    {
        ticks += 1;
        hurt = Hurt(5);
        hurtLess = Hurt(amount: 1);
        wrapped = (int)Wrap(540f);
        var up = new Vector3(1, 2, 3);
        flat = Flat(up);
        total = (int)(flat.x + flat.y + flat.z + up.y);

        wave = new Wave(3, 0.5f);
        next = new Wave(count: 5, delay: 1f);
        single = new Wave(7);

        // An infinity kept and worked on is still infinity to every test
        best -= 1f;
        lowest += ticks;
        stillFar = best == Mathf.Infinity && Mathf.Infinity == best && !(best != float.PositiveInfinity);
        isFar = float.IsInfinity(best) && float.IsPositiveInfinity(best) && !float.IsNegativeInfinity(best);
        isLow = lowest == Mathf.NegativeInfinity && float.IsNegativeInfinity(lowest) && float.IsInfinity(lowest);
        doubled = best * 2f;
        pastFar = doubled == Mathf.Infinity && float.IsInfinity(doubled) && -doubled == float.NegativeInfinity;
        halved = best * 0.5f;
        noLongerFar = halved == Mathf.Infinity || float.IsInfinity(halved);
        noNumber = float.IsNaN(doubled - doubled) && !float.IsNaN(halved);

        Debug.Log(ticks);
        Debug.LogFormat("{0} of {1:F1}", hurt, flat.z);
        Debug.LogErrorFormat("none");
    }
}
