using PurrNet.Cheetah;
using UnityEngine;

// Moves only what is shown
public partial class Badge : SimulatedIdentity
{
    public Transform icon;
    public int rank;

    [View]
    void Show()
    {
        icon.localScale = Vector3.one * rank;
    }

    [Simulate]
    void Rank()
    {
        rank++;
        View(() => icon.localPosition = Vector3.up * rank);
    }
}
