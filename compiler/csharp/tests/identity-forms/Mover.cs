using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

public class Mover : SimulatedIdentity
{
    public Vector3 velocity;
    public float turn = 90;
    float age;                                      // Private and not serialized: state all the same
    [System.NonSerialized] public int born;

    // system Mover_Move(mut Transform transform, Mover mover, Time time)
    [Simulate]
    void Move() => transform.localPosition += velocity * Match.deltaTime;

    // Unity's Rotate turns in the entity's own space: localRotation times the turn
    [Simulate]
    void Turn()
    {
        transform.Rotate(0, turn * Match.fixedDeltaTime, 0);
        transform.Rotate(new Vector3(0, turn, 0) * Match.dt);
        transform.Rotate(Vector3.up, turn * Match.dt);
        transform.Rotate(Vector3.up * turn, Space.Self);
    }

    // A name for the Transform, and the members that set or give two values at once
    [Simulate]
    void Settle()
    {
        var t = transform;
        if (t.localPosition.y < 0)
        {
            transform.SetLocalPositionAndRotation(Vector3.zero, Quaternion.identity);
            t.localScale = Vector3.one;
            t.localEulerAngles = new Vector3(0, turn + 90, 0);
        }
        transform.GetLocalPositionAndRotation(out var at, out var facing);
        velocity = facing * Vector3.forward * at.magnitude;
    }

    // The place in the world is read like any other. Writing it costs a method its threads only where an entity it
    // runs for can be under a parent, which the whole game decides and purrc knows: in this game nothing is given a
    // parent, so `position` is the entity's own place, `Wrap` runs across threads (threads.expected), and the hint
    // PCS0900 is not said. It is said where the schedule has the method on one thread (identity-places,
    // identity-places-run), and never where there is no schedule to ask.
    [Simulate]
    void Wrap()
    {
        if (transform.position.x > 100) transform.position = Vector3.zero;
        transform.Translate(0, 1, 0, Space.World);
    }

    // system Mover_Grow(mut Transform transform, mut Mover mover, Time time): the tick's time and number, and the
    // Transform the function it calls reaches
    [Simulate]
    void Grow()
    {
        age = Match.time;
        born = Match.tick;
        Nudge(0.5f);
    }

    // void Mover_Nudge(mut Transform transform, Mover mover, Time time, float amount): a function is handed the same
    void Nudge(float amount) => transform.localPosition += velocity.normalized * amount * Match.deltaTime;

    // Purr's own Time as a parameter is still the clock
    [Simulate]
    void Old(in PurrNet.Cheetah.Builtins.Time time)
    {
        if (time.t - age > 60) Destroy(gameObject);
    }
}

// ---- Where entities are made ----
