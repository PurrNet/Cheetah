// ...and asked by another object's

using PurrNet.Cheetah;
using UnityEngine;

public class Watcher : SimulatedIdentity
{
    public Holder boxed, scenery, character, bare;
    public bool boxedHas, sceneryHas, characterHas, bareHas;
    public int all;

    [Simulate]
    void Asked()
    {
        boxedHas = boxed.GetComponent<PurrRigidbody>() != null;
        sceneryHas = scenery.GetComponent<PurrRigidbody>() != null;
        characterHas = character.gameObject.GetComponent<PurrRigidbody>() != null;
        bareHas = bare.HasComponent<PurrRigidbody>();
        all = FindObjectsOfType<PurrRigidbody>().Length; // expect: PCS0933
    }
}
