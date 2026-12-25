using PurrNet.Cheetah;

// Turns the plank back on in its sixth tick: Box2D.Off goes with UnityEngine.Inactive
public class Keeper : SimulatedIdentity
{
    public int ticks;
    public Plank plank;

    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == 6) plank.gameObject.SetActive(true); // expect: PCS0938
    }
}
