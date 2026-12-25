using PurrNet.Cheetah;
using UnityEngine;

// Match.FindAll of a class in plain C#, which reads component structs
public class Snapper : SimulatedIdentity
{
    public float yaw;

    [Simulate]
    void Tick() => yaw += 1;
}

public class SnapperHud : MonoBehaviour
{
    void LateUpdate()
    {
        var rows = Match.FindAll<Snapper>(); // expect: PCS0525
    }
}
