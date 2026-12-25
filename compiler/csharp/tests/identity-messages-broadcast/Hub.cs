using PurrNet.Cheetah;
using UnityEngine;

// On the tree's root: heals everything under it each tick, marks it once, marks what is above the leaf once, and turns
// B off on the third tick
public class Hub : SimulatedIdentity
{
    public static int marks;
    public Leafer leaf;
    public Health b;
    public int ticks, down, up;

    [Simulate] public void OnTick()
    {
        ticks++;
        BroadcastMessage("Heal", 1);
        if (ticks == 1)
        {
            marks = 0;
            gameObject.BroadcastMessage("Mark"); // expect: PCS0902
            down = marks;
        }
        if (ticks == 2)
        {
            marks = 0;
            leaf.SendMessageUpwards("Mark", SendMessageOptions.DontRequireReceiver); // expect: PCS0902
            up = marks;
        }
        if (ticks == 3)
            b.gameObject.SetActive(false); // expect: PCS0938
    }
}
