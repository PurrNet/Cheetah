using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

public class Pack : SimulatedIdentity
{
    public List<Pack> packs = new List<Pack>();
    public List<Den> dens = new List<Den>();
    [FormerlySerializedAs("callers")] public List<IHowl> howlers = new List<IHowl>();
    public IHowl leader;
    [SerializeField] IHowl second;
    [Local] public IHowl heard;
    public int counted;

    [Simulate]
    void Count()
    {
        counted = packs.Count + dens.Count + howlers.Count;
        leader?.Howl();
        second?.Howl();
    }
}
