using PurrNet.Cheetah;
using UnityEngine;

public enum UnitState { Idle, Moving }

public class Unit : SimulatedIdentity
{
    public int team;
    public UnitState state = UnitState.Idle;
    public Vector3 destination;
    public Unit attackTarget;
    public int moved;
    public int held;

    public void MoveTo(Vector3 point)
    {
        destination = point;
        attackTarget = null;
        state = UnitState.Moving;
    }

    public void Place(Vector3 at) => transform.position = at;

    public void Hold(int at) => held = at;

    [Simulate]
    void Walk()
    {
        if (state == UnitState.Moving)
            moved++;
    }
}
