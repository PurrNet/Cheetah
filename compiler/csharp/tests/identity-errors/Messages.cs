using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages: a marked one is the simulation's under Unity's name where the mark is the one its name goes with
// (Update, FixedUpdate and LateUpdate with [Simulate]; Awake, Start, OnEnable, OnDisable and OnDestroy with [On<T>]), and an
// unmarked one that changes simulation state is told the mark.
public class Messages : SimulatedIdentity
{
    public int hp;
    [Local] public float shown;

    [Simulate]
    void Start() => hp += 1; // expect: PCS0519

    [View]
    void Update() => shown = hp; // expect: PCS0519

    [On<Events.Spawned>]
    void LateUpdate() => hp += 1; // expect: PCS0519

    [On<Events.Destroyed>]
    void Awake(Events.Destroyed destroyed) => hp = 0; // expect: PCS0519

    [Command]
    void OnEnable([Sender] PlayerID sender = default) => hp = 1; // expect: PCS0519

    void FixedUpdate() => hp -= 1; // expect: PCS0506

    void OnDestroy()
    {
        shown = 0;
        Refill(); // expect: PCS0506
    }

    void Refill() => hp = 100;

    [On<Events.EarlySpawned>]
    void Filled(Events.EarlySpawned spawned) => Refill();
}
