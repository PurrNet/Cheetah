using PurrNet.Cheetah;
using UnityEngine;

// ...a command calls, which is one for every class
public class Worm : SimulatedIdentity
{
    public int speed = 2;
    public float crawled;

    public virtual int Speed => speed;

    public void Crawl()
    {
        transform.position += new Vector3(Speed, 0, 0);
        crawled = transform.position.x;
    }

    [Command, WithOwnership]
    public void Go() => Crawl();

    [Simulate]
    void Tick() => Go();
}
