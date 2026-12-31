using PurrNet.Cheetah;
using UnityEngine;

// Flies by a ray each tick
public class RayBullet : SimulatedIdentity
{
    public float speed = 40;
    public bool stopped;

    [Simulate]
    void FixedUpdate()
    {
        if (stopped) return;
        float step = speed * Match.deltaTime;
        if (Physics.Raycast(transform.position, transform.right, out RaycastHit hit, step))
        {
            transform.position = hit.point;
            stopped = true;
        }
        else transform.position += transform.right * step;
    }
}
