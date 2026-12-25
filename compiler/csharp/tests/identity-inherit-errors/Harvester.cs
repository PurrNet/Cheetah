using PurrNet.Cheetah;
using UnityEngine;

public class Harvester : Unit
{
    public int carried;

    public override int MaxHealth => 80;

    // A property of Harvester's component that reads Unit's field, another component: with a `get` alone it is
    // handed it as a method is (tests/identity-reach-properties); a `set` beside it is refused, and stays plain C#,
    // whose write of the field is this machine's alone
    public int Load { get => carried + health; set => carried = value - health; } // expect: PCS0506

    // Hides Unit's field: which one a line reaches would turn on the type it is written through
    public new int seen; // expect: PCS0501

    // Hides Unit's members without writing `new`
    public int speed; // expect: PCS0501
    public void Hurt(int amount) => _ = carried + amount; // expect: PCS0501
    protected int Ping() => carried; // expect: PCS0501
    protected int Ping(int by) => carried + by; // overload, not hiding

    // Same private Unity message name as Unit's: Unity would only run Harvester's, while Purr would run both
    [On<Events.Enabled>]
    void OnEnable() => carried++; // expect: PCS0501

    // Removing a subclass of a tree: an entity is one class of its tree, so Harvester can't be taken off while keeping Unit
    [On<Promoted>]
    void Demote(Promoted promoted) => RemoveComponent<Harvester>(); // expect: PCS0505

    [Simulate]
    protected override void Tick()
    {
        base.Tick();
        carried += Load; // expect: PCS0517
    }

    // Marked as another kind than what it replaces
    [Simulate]
    protected override void Rest() => carried--; // expect: PCS0501

    public override void Push() => transform.localPosition += Vector3.up;

    public override int Strength() => carried;
}
