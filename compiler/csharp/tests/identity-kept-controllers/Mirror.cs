// Its own CharacterController by two names: beside it, and by a field that code found, which may be any object's. What a
// line sets by one name, the line after it reads by the other.

using PurrNet.Cheetah;
using UnityEngine;

public class Mirror : SimulatedIdentity
{
    public PurrCharacterController mine;
    public float slope, slopeSet, height, heightSet, sum;

    [Simulate]
    void Find()
    {
        if (mine != null) return;
        foreach (var each in Object.FindObjectsByType<PurrCharacterController>(FindObjectsSortMode.None)) // expect: PCS0933
            if (each.gameObject == gameObject) mine = each;
    }

    [Simulate, After(nameof(Find))]
    void Turn()
    {
        if (mine == null) return; // expect: PCS0902
        var own = GetComponent<PurrCharacterController>();
        slope = mine.slopeLimit; // expect: PCS0902
        own.slopeLimit = slope == 30 ? 40 : 30;
        slopeSet = mine.slopeLimit; // expect: PCS0902
        height = mine.height; // expect: PCS0902
        own.height = height == 1.5f ? 1.25f : 1.5f;
        heightSet = mine.height; // expect: PCS0902
        sum = mine.height + own.height; // expect: PCS0902
    }
}
