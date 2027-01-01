using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public enum Mood { Calm, Angry, Scared }

public interface IThreat { bool Threatens(PlayerID player); }

// A virtual one, which simulated code, plain C# and an interface's method may call as they call any other method
public partial class Enemy : SimulatedIdentity, IThreat
{
    public PlayerID target;
    public Mood mood;
    public List<PlayerID> seen = new List<PlayerID>();
    public Health shield;
    public float range = 5;

    public bool Hunting => mood == Mood.Angry && target != default;

    [ShouldPredict]
    protected virtual bool ChasesMe(PlayerID player) => target == player;

    [Simulate]
    void Move()
    {
        if (ChasesMe(owner)) transform.position += Vector3.forward;
    }

    void Update()
    {
        if (ChasesMe(default)) Debug.Log("nobody is chased");
    }
}

// ...and one more in another part of the class: the enemy is predicted if either says so
public partial class Enemy
{
    [ShouldPredict]
    public bool Threatens(PlayerID player) => Hunting && seen.Contains(player);
}
