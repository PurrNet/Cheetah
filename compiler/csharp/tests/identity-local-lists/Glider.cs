using System.Collections.Generic;
using PurrNet.Cheetah;

public struct SampleTickEvent : IEvent { public int tick; }

public class Glider : SimulatedIdentity
{
    [Local] public readonly List<SampleTickEvent> samples = new();
    [Local] public readonly List<SampleTickEvent> verified = new();

    [On<SampleTickEvent>, Local]
    void Hear(SampleTickEvent sample) => samples.Add(sample);

    [On<SampleTickEvent>, Local, Verified]
    void Confirm(SampleTickEvent sample) => verified.Add(sample);
}

public struct Main : IScene { }
