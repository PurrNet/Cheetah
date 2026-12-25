// The game's own data, as Unity developers write it: a class Unity saves with the object and shows in the Inspector.
// No code changes a `Wave` or a `Reward` after it is made, so a copy of one is the thing itself: the simulation keeps
// each as a value, and a local, a loop, a method's parameter and a second place that holds one all read what C# reads.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

[Serializable]
public class Reward
{
    public int gold;
    public string title = "none";
}

[Serializable]
public class Wave
{
    public int count;
    public float rate = 1f;
    public Transform gate;                                  // An object of the scene: the entity it is of
    public Reward reward;                                   // Another class of the game's data, held whole
    public List<int> bonus = new List<int>();
    [SerializeField] private int hidden = 2;                // A private field is the value's too

    public float Length => count / rate;
    public bool Lasts(float seconds) => Length > seconds && hidden > 0;
}

public class WaveSpawner : SimulatedIdentity
{
    // A class declared inside the script it belongs to
    [Serializable]
    public class Step
    {
        public int at;
        public int worth = 1;
    }

    public List<Wave> waves = new List<Wave>();
    public List<Step> steps = new List<Step>();
    public Wave boss;
    public Wave picked;
    public List<Wave> seen = new List<Wave>();
    public int index;
    public int sent;
    public int gold;
    public float longest;
    public Vector3 gateAt;

    // Only plain C# names this one: it stays plain C#'s own, no part of what the simulation keeps
    public Reward shownLast = new Reward();

    [Simulate]
    void Update()
    {
        if (index >= waves.Count)
            return;
        // A local bound to an element: a copy of what never changes
        Wave wave = waves[index];
        sent += wave.count;
        gold += wave.reward.gold + Worth(wave) + boss.reward.gold;
        if (wave.Lasts(2f))
            longest = Mathf.Max(longest, wave.Length);
        if (wave.gate != null)
            gateAt = wave.gate.position;
        foreach (int extra in wave.bonus)
            gold += extra;
        // Each of them
        foreach (Wave each in waves)
            sent += each.count;
        foreach (Step step in steps)
            if (step.at == index)
                gold += step.worth;
        // A second place that holds one: nothing changes a Wave, so the two can't be told apart
        picked = wave;
        seen.Add(waves[0]);
        // Made in code
        if (index == 1)
            seen.Add(new Wave { count = 3, rate = 2f, reward = new Reward { gold = 5 } });
        index++;
    }

    static int Worth(Wave wave) => wave.count * 2 + wave.reward.title.Length;

    void LateUpdate()
    {
        shownLast.gold = gold;
    }
}
