// The object's own body and struct component, read after they were changed by a reference that may be this very object:
// each method that does has the component itself (`mut`), and a struct's local is the copy C# makes. What .NET can run of
// it is held to .NET's answers in tests/same_answers/cases/csharp/beside.txt.
using PurrNet.Cheetah;
using UnityEngine;

public struct Armor : IComponent { public int left; }

[RequireComponent(typeof(PurrRigidbody))]
public class Ball : SimulatedIdentity
{
    public Ball other;
    public PurrRigidbody kept;
    public float seen;
    public int was, now;

    public void Push() => GetComponent<PurrRigidbody>().linearVelocity = Vector3.up;

    [Simulate]
    void ByCall()
    {
        var body = GetComponent<PurrRigidbody>();
        other.Push(); // expect: PCS0938
        seen = body.linearVelocity.y;
    }

    [Simulate]
    void ByReference()
    {
        kept.linearVelocity = Vector3.up; // expect: PCS0938
        seen = GetComponent<PurrRigidbody>().linearVelocity.y;
    }

    // Read before the change alone: a copy says the same
    [Simulate]
    void Before()
    {
        seen = GetComponent<PurrRigidbody>().linearVelocity.y;
        kept.linearVelocity = Vector3.up; // expect: PCS0938
    }

    void Wear() { if (TryGetComponent(out Armor armor)) armor.left = 5; } // expect: PCS0901

    [Simulate]
    void Copied()
    {
        var armor = GetComponent<Armor>();
        Wear();
        was = armor.left;
        now = GetComponent<Armor>().left;
    }

    // One its test at the top gives is a copy too, where the method doesn't write through it
    [Simulate]
    void Tested()
    {
        if (!TryGetComponent(out Armor armor)) return;
        Wear();
        was = armor.left;
        now = GetComponent<Armor>().left;
    }

    [Simulate]
    void Worn()
    {
        if (!TryGetComponent(out Armor armor)) return;
        armor.left--;
        Wear();
        now = armor.left;
    }

    [Simulate]
    void Alone()
    {
        if (!TryGetComponent(out Armor armor)) return;
        was = armor.left;
    }
}

public struct Main : IScene { }

public static class Starts
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Ball(), new PurrNet.Cheetah.Game.Box3D.Body(), new Armor { left = 1 });
}
