// Every form of the simulated identity spelling, each with the Purr it lowers to in a comment (the expected file pins
// it). An identity is only a spelling: each method here is the system, handler, view or command a static method
// would have been, handed what its code uses of its entity.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

// ---- A class is a component: its fields, public or not ----

public class Health : SimulatedIdentity
{
    public int hp = 100;
    [SerializeField] int armor;                     // Private fields are the component's too
    [FormerlySerializedAs("heal")] public int regen = 1;
    [field: SerializeField] public int Cap { get; set; } = 100;
    [Local] public float shown;                     // This machine's: a view writes it
    [field: Local] public float Glow { get; set; }  // This machine's too: on an auto-property the attribute is its field's
    public ParticleSystem sparks;                   // Unity's own object: no part of the component

    // ---- Filters from code: a test at the top that returns ----

    // system Health_Bleed(mut Health health, without Shielded)
    [Simulate]
    void Bleed()
    {
        if (HasComponent<Shielded>()) return;
        hp -= 1;
    }

    // The component a test gives is one the entity may not have: the method runs where it does.
    // system Health_Burn(mut Health health, Burning burning)
    [Simulate, After(nameof(Bleed))]
    void Burn()
    {
        if (!TryGetComponent(out Burning burning)) return;
        hp -= burning.heat;
    }

    // system Health_Soak(mut Shielded shield, with Health): Unity's own test, and nothing of Health is read
    [Simulate]
    void Soak()
    {
        var shield = GetComponent<Shielded>();
        if (shield == null) return;
        shield.left -= 1;
    }

    // system Health_Mend(mut Health health, Medic medic, without Burning): two tests in one condition
    [Simulate]
    void Mend()
    {
        var medic = GetComponent<Medic>();
        if (medic is null || HasComponent<Burning>()) return;
        hp += medic.rate;
        if (hp > Cap) hp = Cap;
    }

    // system Health_Rest(mut Health health, with Medic, without Shielded): a Unity object is true while it exists
    [Simulate]
    void Rest()
    {
        if (!GetComponent<Medic>()) return;
        if (GetComponent<Shielded>() != null) return;
        hp += regen;
    }

    // ---- The same tests further down: asked of the World, with a hint to move them up ----

    // system Health_Check(mut Health health, World world): `world.Has<Burning>(this)`, `world.TryGet<Medic>(this, ...)`
    [Simulate]
    void Check()
    {
        armor += 1;
        if (HasComponent<Burning>()) armor -= 1; // expect: PCS0901
        if (TryGetComponent(out Medic medic)) hp += medic.rate; // expect: PCS0901
        var shield = GetComponent<Shielded>(); // expect: PCS0901
        if (shield != null && shield.left > 3) hp += 1;
    }

    // One the code changes is edited where its test is: world.Edit<Burning>(this, burning) { ... }, which keeps the
    // system on one thread (the hint says so)
    [Simulate]
    void Chill()
    {
        armor += 1;
        if (TryGetComponent(out Burning burning)) // expect: PCS0901
        {
            burning.heat -= 1;
        }
    }

    // ...or for the rest of the method
    [Simulate]
    void Quench()
    {
        armor += 1;
        if (!TryGetComponent(out Burning burning)) return; // expect: PCS0901
        burning.heat = 0;
        burning.Cool(1);
    }

    // ---- Methods that are no system: functions, handed what their code reaches ----

    // void Health_Hurt(mut Health health, int amount)
    public void Hurt(int amount) => hp -= amount > armor ? amount - armor : 0;

    // bool Health_Dead(Health health)
    public bool Dead() => hp <= 0;

    // bool Health_Safe(Health health, World world, Entity self): one that asks about its entity is handed the entity
    // and the World by the method that calls it
    bool Safe() => hp > 50 || HasComponent<Shielded>(); // expect: PCS0901

    // void Health_Patch(Health health, Entity self): a command called for the entity a function is handed. Views
    // call it: a command sent from a function is this machine's player's
    void Patch()
    {
        if (hp < 5) Heal(5);
    }

    // ---- What a method does to its entity ----

    // system Health_Expire(Health health): Destroy(entity) and Unity's Destroy(gameObject) are this.Destroy()
    [Simulate]
    void Expire()
    {
        if (Dead()) Destroy(entity);
        if (hp > Cap * 2) Destroy(gameObject);
    }

    // [Before(Health_Expire)] system Health_Warn(Health health, World world): the order names the method, and
    // Unity's print is the log
    [Simulate, Before(nameof(Expire))]
    void Warn()
    {
        if (!Safe()) print("low");
    }

    // command(int amount) Health_Heal(mut Health health, PlayerID sender)
    [Command]
    void Heal(int amount, [Sender] PlayerID sender = default) => hp += amount;

    // command() Health_Ignite(with ownership, with Health): the owner alone may send it, so no sender is checked
    [Command, WithOwnership]
    void Ignite() => AddComponent(new Burning { heat = 5 });

    // view Health_Show(mut Health health): a view's Time.deltaTime is the frame's, and it calls a command as a method
    [View]
    void Show()
    {
        shown = Mathf.Lerp(shown, hp, 10 * Time.deltaTime);
        Glow = shown * 0.5f;
        if (hp < 10) Heal(1);
        Patch();
    }
}
