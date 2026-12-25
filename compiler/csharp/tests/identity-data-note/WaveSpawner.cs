using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class WaveSpawner : SimulatedIdentity
{
    public List<Wave> waves = new List<Wave>();   // List<Wave> waves = [];
    public Wave current;                          // a second place that holds one: nothing changes a Wave
    public int index;
    public int sent;
    public float wait;

    // system (mut WaveSpawner waveSpawner): across threads
    [Simulate]
    public void OnTick()
    {
        if (index >= waves.Count) return;
        Wave wave = waves[index];                 // Wave wave = waveSpawner.waves[waveSpawner.index];
        sent += wave.count;
        wait = wave.count / wave.rate;
        current = wave;                           // waveSpawner.current = wave;
        index++;
    }
}
