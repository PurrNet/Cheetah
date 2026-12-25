// The small forms in static methods: the twin of ../identity-small, whose schedule must be this one's.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Debug = UnityEngine.Debug;

[assembly: Settings(title = "Small", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public enum Mood { Calm, Angry }

[Serializable]
public struct Wave
{
    public int count;
    public float delay;
    public Mood mood;

    public Wave(int count, float delay)
    {
        this.count = count;
        this.delay = delay;
        mood = count > 3 ? Mood.Angry : Mood.Calm;
    }

    public Wave(int count) => (this.count, delay, mood) = (count, 0f, Mood.Calm);
}

public struct Camp : IComponent
{
    [Default(20)] public int hp;
    [Default(2)] public int armor;
    public int ticks, hurt, hurtLess, wrapped, total;
    public Wave wave, next, single;
    [Default(float.MaxValue)] public float best;
    [Default(float.MinValue)] public float lowest;
    public float doubled, halved;
    public bool stillFar, isFar, isLow, pastFar, noLongerFar, noNumber;
    public Vector3 flat;
}

public static class Camps
{
    static int Hurt(ref Camp camp, int amount)
    {
        amount -= camp.armor;
        if (amount < 0) amount = 0;
        camp.hp -= amount;
        return amount;
    }

    static float Wrap(float angle)
    {
        while (angle > 180f) angle -= 360f;
        while (angle < -180f) angle += 360f;
        return angle;
    }

    static Vector3 Flat(Vector3 v)
    {
        v.y = 0;
        return v;
    }

    static int Apply(Func<int, int> change, int value) => change(value);

    [View, Native]
    static void Show(Camp camp)
    {
        Debug.Log(Apply(x => { return x * 2 + 1; }, camp.ticks));
    }

    [Simulate]
    static void Tick(ref Camp camp)
    {
        camp.ticks += 1;
        camp.hurt = Hurt(ref camp, 5);
        camp.hurtLess = Hurt(ref camp, amount: 1);
        camp.wrapped = (int)Wrap(540f);
        var up = new Vector3(1, 2, 3);
        camp.flat = Flat(up);
        camp.total = (int)(camp.flat.x + camp.flat.y + camp.flat.z + up.y);

        camp.wave = new Wave(3, 0.5f);
        camp.next = new Wave(count: 5, delay: 1f);
        camp.single = new Wave(7);

        camp.best -= 1f;
        camp.lowest += camp.ticks;
        camp.stillFar = camp.best == Mathf.Infinity && Mathf.Infinity == camp.best && !(camp.best != float.PositiveInfinity);
        camp.isFar = float.IsInfinity(camp.best) && float.IsPositiveInfinity(camp.best) && !float.IsNegativeInfinity(camp.best);
        camp.isLow = camp.lowest == Mathf.NegativeInfinity && float.IsNegativeInfinity(camp.lowest) && float.IsInfinity(camp.lowest);
        camp.doubled = camp.best * 2f;
        camp.pastFar = camp.doubled == Mathf.Infinity && float.IsInfinity(camp.doubled) && -camp.doubled == float.NegativeInfinity;
        camp.halved = camp.best * 0.5f;
        camp.noLongerFar = camp.halved == Mathf.Infinity || float.IsInfinity(camp.halved);
        camp.noNumber = float.IsNaN(camp.doubled - camp.doubled) && !float.IsNaN(camp.halved);

        Debug.Log(camp.ticks);
        Debug.LogFormat("{0} of {1:F1}", camp.hurt, camp.flat.z);
        Debug.LogErrorFormat("none");
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Camp());
    }
}
