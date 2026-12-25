using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// A command is one, sent to an entity by its name, whichever class the entity is: what it calls and reads that a Wizard
// overrides is a Wizard's for a Wizard, and so is what an `Invoke` names
public class Caster : SimulatedIdentity
{
    public int mana = 20, chimed, chanted, fizzled;

    // Read as it stands where it is asked, whatever the line before it changed
    protected virtual int Cost => mana > 15 ? 3 : 2;

    [Command]
    public void Cast(int times, [Sender] PlayerID sender = default)
    {
        for (int i = 0; i < times; i++) Spend();
        Chime(Chime_any(mana));
        mana -= Cost;
        StartCoroutine(Chant());
        Invoke(nameof(Fizzle), 0.2f);
    }

    // No class overrides it, and what it reads one does
    void Spend() => mana -= Cost;

    protected virtual void Chime(int by) => chimed += by;

    // Named as the function that picks a Chime would be
    int Chime_any(int by) => by;

    protected virtual IEnumerator Chant()
    {
        chanted += 1;
        yield return null;
        chanted += 10;
    }

    protected virtual void Fizzle() => fizzled += 1;
}
