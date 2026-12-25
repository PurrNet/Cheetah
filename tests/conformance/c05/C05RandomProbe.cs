// C05_determinism_math — Unity (C#): Purr's built-in match Random (Random.NextFloat()) as `UnityEngine.Random.value`.

using PurrNet.Cheetah;
using Unity.Mathematics;

public class C05RandomProbe : SimulatedIdentity
{
    public float sum;
    public float lastRoll;
    public int rolls;

    [Simulate]
    void Tick()
    {
        float r = UnityEngine.Random.value;
        lastRoll = r;
        sum = sum + r * math.sqrt((float)(rolls + 1));
        rolls += 1;
    }
}
