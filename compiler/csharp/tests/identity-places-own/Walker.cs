using PurrNet.Cheetah;
using UnityEngine;

// The same in methods the tick's method calls, as a class with its Update split up has it: each is handed what is
// above the entity, which the tick's method reads
public class Walker : SimulatedIdentity
{
    public float speed = 2;
    public Vector3 ahead;

    [Simulate]
    void Tick()
    {
        Move();
        ahead = Ahead(speed);
    }

    void Move() => Step(Match.deltaTime);

    void Step(float seconds) => transform.position += transform.forward * speed * seconds;

    Vector3 Ahead(float far) => transform.position + transform.forward * far;
}
