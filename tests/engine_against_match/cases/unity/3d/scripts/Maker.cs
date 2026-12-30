using PurrNet.Cheetah;
using UnityEngine;

// Makes three of a prefab, one each ten ticks, and tells where they are
public class Maker : SimulatedIdentity
{
    public Named prefab;
    public int made, ticks;
    public Vector3 first, second, third;
    Named one, two, three;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 10) { one = Instantiate(prefab, new Vector3(0, 2, 0), Quaternion.identity); one.number = 1; made++; }
        if (ticks == 20) { two = Instantiate(prefab, new Vector3(3, 3, 0), Quaternion.Euler(0, 45, 0)); two.number = 2; made++; }
        if (ticks == 30) { three = Instantiate(prefab, transform.position + Vector3.up * 5, transform.rotation); three.number = 3; made++; }
        if (one != null) first = one.transform.position;
        if (two != null) second = two.transform.position;
        if (three != null) third = three.transform.position;
    }
}
