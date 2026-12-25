using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;
using Clock = PurrNet.Cheetah.Match;
using static PurrNet.Cheetah.Match;

public class Clocks : SimulatedIdentity
{
    public float age;
    [Local] public float shown;

    [Simulate]
    void Unscaled() => age += Match.unscaledDeltaTime;

    [Simulate]
    void UnscaledTime() => age += Match.unscaledTime;

    [Simulate]
    void UnityDelta() => age += Time.deltaTime; // expect: PCS0588

    [Simulate]
    void UnityTime() => age += Time.time; // expect: PCS0588

    [Simulate]
    void UnityScale() => Time.timeScale = 0; // expect: PCS0588

    [Simulate]
    void Frames() => age += Time.frameCount; // expect: PCS0588

    [Simulate]
    void Real() => age = Time.realtimeSinceStartup; // expect: PCS0588

    // In simulated code, `Match.deltaTime` is the match's tick; in plain `[View]`, `Time.deltaTime` is Unity's frame
    [Simulate]
    void Tick() => age += Match.deltaTime;

    [View]
    void Show() => shown = Time.deltaTime;

    void LogTick() => Debug.Log(Clock.tick); // expect: PCS0588
    float Frame() => dt; // expect: PCS0588
    void Pause() => Match.timeScale = 0; // expect: PCS0588
    string Label() => nameof(Match.tick);
    int Read(int tick) => tick;
}
