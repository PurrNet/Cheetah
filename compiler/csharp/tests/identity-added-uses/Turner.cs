using PurrNet.Cheetah;
using UnityEngine;

// Added, taken away and added again: what a line sees is what the object is left with, were the tick to end there
public class Turner : SimulatedIdentity
{
    public int ticks, gone, again, last, changed, replaced;

    [Simulate]
    void Turns()
    {
        ticks++;
        if (ticks == 1)
        {
            gameObject.AddComponent<Shield>();
            Destroy(GetComponent<Shield>());
            gone = HasComponent<Shield>() ? 0 : 1;
            AddComponent(new Shield { power = 5 });
            again = GetComponent<Shield>().power;
            AddComponent(new Shield { power = 6 });
            last = GetComponent<Shield>().power;
        }
        if (ticks == 3)
        {
            RemoveComponent<Shield>();
            var shield = gameObject.AddComponent<Shield>();
            shield.power += 8; // expect: PCS0906
            changed = GetComponent<Shield>().power;
        }
        if (ticks == 5)
        {
            gameObject.AddComponent<Shield>().power = 20;
            replaced = GetComponent<Shield>().power;
        }
    }
}
