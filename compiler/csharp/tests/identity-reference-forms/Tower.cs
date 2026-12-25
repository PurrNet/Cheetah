using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Tower : SimulatedIdentity
{
    public Enemy target;                // Set in the Inspector, or by code
    public Enemy other;
    public List<Enemy> marked = new List<Enemy>();
    [Length(2)] public Enemy[] guards;
    public int power;
    public int seen;
    public float cooldown;
    public float reach = 4;
    public Vector3 at;

    // ---- Reads: through the World ----

    [Simulate]
    void Read() => seen = target.health; // expect: PCS0938

    [Simulate]
    void ReadChain() => seen = target.next.health + target.Left(2); // expect: PCS0938

    [Simulate]
    void ReadLocal()
    {
        var enemy = target;
        seen = enemy.health; // expect: PCS0938
    }

    [Simulate]
    void ReadOr() => seen = target?.health ?? -1;

    // As the tick started: no system waits over it
    [Simulate]
    void ReadBefore() => seen = target.Previous().health; // expect: PCS0938

    // ---- Tests against null: is there such an entity with the component now ----

    [Simulate]
    void Tests()
    {
        if (target == null) seen = 0;
        if (target != null) seen += 1;
        if (target) seen += 1;
        if (!target) seen -= 1;
        if (target is null) seen = 0;
        if (target is not null) seen += 1;
        if (target.Previous() == null) seen = 0;
        if (target != null && target.IsDead()) target = null;
    }

    // ---- The reference as a value: the entity ----

    [Simulate]
    void Values()
    {
        if (target == other) seen += 1;
        if (target != null) target = target.next;
        else target = other;
        marked.Add(target);
        if (marked.Count > 4) marked.RemoveAt(0);
    }

    // ---- Changes: each an Edit, which Purr puts off to the end of the method where its block reads no World ----

    [Simulate]
    void Write() => target.health -= power; // expect: PCS0938

    // The test that guards a change is the Edit's own: it skips an entity that is gone or has none
    [Simulate]
    void WriteGuarded()
    {
        if (target == null) return;
        target.health -= power;
    }

    // What the guard reads of the same component is tested inside the block
    [Simulate]
    void WriteTested()
    {
        if (target == null || target.health <= 0) return;
        target.health -= power;
        target.armor = 0;
    }

    // Changes in a row are one Edit
    [Simulate]
    void WriteSeveral()
    {
        target.health -= power; // expect: PCS0938
        target.armor += 1;
        target.aim = at;
    }

    [Simulate]
    void WriteIf()
    {
        if (target != null && target.health > power) target.health -= power;
    }

    [Simulate]
    void WriteLoop()
    {
        for (int i = 0; i < power; i++) target.health -= i; // expect: PCS0938
    }

    // What the change reads of another component is read before the block
    [Simulate]
    void WriteFromBody()
    {
        if (target == null) return;
        target.health -= (int)target.GetComponent<Body>().mass;
    }

    // Read as the tick started, another Enemy is no read of this tick's
    [Simulate]
    void WriteFromBefore() => target.health -= other.Previous().armor; // expect: PCS0938

    // Read as it is now, it may be the entity the change is for: one thread
    [Simulate]
    void WriteFromOther() => target.health -= other.armor; // expect: PCS0902 PCS0938

    // A change of its own entity beside the Edit
    [Simulate]
    void WriteOwnToo()
    {
        if (target == null) return;
        target.health -= power;
        seen += 1;
    }

    // ---- What a change takes of the row is worked out in the row, before the Edit ----

    // The code's own test stays where it is, and so does the test of the reference, since something is worked out
    // for the block: a tower that is cooling down or has no target does none of the work. What the guard reads of
    // the target is tested in the block
    [Simulate]
    void Fire()
    {
        if (cooldown > 0 || target == null || target.health <= 0) return;
        target.health -= (int)(power * Mathf.Sqrt(reach));
    }

    [Simulate]
    void FireIf()
    {
        if (target != null && cooldown <= 0 && target.armor < power) target.health -= (int)(power * Mathf.Sqrt(reach));
    }

    // Nothing to work out: the test of the reference is the Edit's own skip
    [Simulate]
    void FireLight()
    {
        if (cooldown > 0 || target == null) return;
        target.health -= power;
    }

    [Simulate]
    void Turn() => target.aim = (at - transform.localPosition).normalized; // expect: PCS0938

    // A method of the other class that changes its fields, and a helper handed it to change
    [Simulate]
    void WriteCall() => target.Hit(power); // expect: PCS0938

    [Simulate]
    void WriteMaybe() => target?.Hit(power);

    [Simulate]
    void WriteHelper()
    {
        if (!Game.Alive(target)) return;
        seen = Game.Worth(target); // expect: PCS0902
        Game.Weaken(target, 2);
    }

    // A change made in a function the method calls is an Edit there: purrc follows the call and puts it off too
    [Simulate]
    void WriteThrough()
    {
        if (cooldown > 0) return;
        Wound((int)(power * Mathf.Sqrt(reach)));
    }

    void Wound(int damage)
    {
        if (target != null) target.health -= damage;
    }

    // Each of a list: the changes are all an entity does, so purrc keeps them in order (threads.expected)
    [Simulate]
    void WriteEach()
    {
        foreach (var enemy in marked) enemy.health -= 1; // expect: PCS0938
    }

    // ---- The other entity's other components ----

    [Simulate]
    void Others()
    {
        seen = (int)target.GetComponent<Body>().mass + target.GetComponent<Armor>().plates; // expect: PCS0938
        if (target.TryGetComponent(out Body body)) seen += (int)body.velocity.x;
        if (target.TryGetComponent(out Armor armor)) seen += armor.plates;
        if (target.HasComponent<Armor>()) seen += 1;
        at = target.transform.localPosition;
    }

    [Simulate]
    void OthersWrite()
    {
        target.GetComponent<Body>().velocity = at; // expect: PCS0938
    }

    [Simulate]
    void OthersMove()
    {
        target.transform.localPosition = at; // expect: PCS0903 PCS0938
    }

    // ---- The other entity ----

    [Simulate]
    void Entities()
    {
        if (target != null && target.IsDead())
        {
            target.entity.Send(new Shot { victim = other, damage = power });
            target.RemoveComponent<Armor>();
            Destroy(target.gameObject);
        }
        if (other != null && other.health > 100) Destroy(other);
    }

    [Simulate]
    void Commands()
    {
        if (seen > 100) target.Stun();
    }

    // What a caller sends an identity's command is a reference
    [Command]
    void Aim(Enemy at, [Sender] PlayerID sender = default) => target = at;

    // ---- What names the same entity ----

    // A reference's gameObject is its entity, as the reference is; an array's element is a reference like a field
    [Simulate]
    void Objects()
    {
        seen = target.gameObject.GetComponent<Enemy>().health; // expect: PCS0938
        if (target.gameObject.TryGetComponent(out Armor armor)) seen += armor.plates;
        if (target.entity == other.entity) seen += 1;
        if (guards[0] != null) seen += guards[0].health;
        guards[1] = target;
    }

    // Another component of the reference's entity, as the tick started; and the entity's own values then
    [Simulate]
    void OthersBefore()
    {
        seen = target.Previous().GetComponent<Armor>().plates; // expect: PCS0938
        if (target.Previous().HasComponent<Body>()) seen += 1;
        if (this.Previous().seen > seen) seen += 1;
    }

    // The nearest up the parents, from the entity and from another: a reference, null where no parent has one
    [Simulate]
    void Parents()
    {
        var owner = GetComponentInParent<Enemy>();
        if (owner != null) seen += owner.health;
        var above = target.GetComponentInParent<Enemy>();
        if (above != target) target = above;
    }
}
