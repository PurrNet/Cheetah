using PurrNet.Cheetah;
using UnityEngine;

// A MonoBehaviour's properties with code, as Unity developers write them over its own fields: each is the
// component's own in Purr, read and set like a field.
public class Health : SimulatedIdentity
{
    public int hp = 5;
    public int max = 10;
    public Mood mood;
    public Pair pair;
    [SerializeField] int hearts = 3;
    public int maxHearts = 3;
    public int age;

    public bool IsDead => hp <= 0;

    // One that names another, and `this.`
    public bool Alive => !IsDead && this.hp > 0;

    public float Normalized => (float)hp / Full;

    // One that only another property names
    int Full => max;

    public bool Angry { get { return mood != Mood.Calm; } }

    public int Hearts
    {
        get { return hearts; }
        private set { hearts = Mathf.Clamp(value, 0, maxHearts); }
    }

    // Statements, a local, an early return, a struct's own property, a function of the game's
    public int Doubled
    {
        get
        {
            int twice = Maths.Twice(hp);
            if (twice > max) return max;
            return twice + pair.Sum;
        }
        set => hp = value / 2;
    }

    // A local with the name of the field, which `this.` reaches past it, and a `value` that is given another
    int armor = 2, shield = 1;
    public int Armor
    {
        get => armor;
        set
        {
            int armor = value;
            if (armor < 0) armor = 0;
            this.armor = armor;
        }
    }
    public int Shield
    {
        get => shield;
        set
        {
            if (value > maxHearts) value = maxHearts;
            shield = value;
        }
    }

    // ...and one that names a tuple's part too
    public int both;
    public int Both { get { int hp = this.hp + 4; var pair = (hp, 2); return pair.hp * 10 + pair.Item2; } }

    // Nothing the simulation runs names these two: they stay C#'s, which plain C# reads
    public int Tripled => hp * 3;
    public string Label => hp + "/" + max;

    [Simulate] public void OnTick()
    {
        age += 1;
        both = Both;
        if (IsDead) return;
        if (age == 2) Hearts -= 1;
        if (age == 2) Armor = -5;
        if (age == 3) Armor += 4;
        if (age == 3) Shield = 9;
        if (age == 4) Shield -= 2;
        if (age == 3) Hearts++;
        if (age == 4) Hearts = 9;
        if (age == 5 && Normalized >= 0.5f && Alive && !Angry) Doubled = 6;
        if (age == 6) hp = Doubled;
        if (age == 7) Hearts = -4;
        if (age == 10)
        {
            hp = 8;
            hp = Doubled;
        }
        if (Weak()) mood = Mood.Angry;
    }

    // A method of the class reads them as the method that calls it does
    bool Weak() => Normalized < 0.25f && this.Alive;

    // Plain C#, which reads any property as it reads a field
    void OnGUI()
    {
        UnityEngine.Debug.Log(Label + " " + Tripled + " " + Hearts + (IsDead ? " dead" : ""));
    }
}
