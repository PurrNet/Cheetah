// What a class's [View] and [On<T>, Local] refuse (PCS0553), each saying what to write instead:
// they are plain C# on the object, so what they can't be handed, what would change the match, and what would leave
// Unity's objects other than the match has them: a simulated object turned on or off or moved, a simulated class
// turned on or off, an object made from a prefab of the simulation's. One method a refusal: a view says its first.
// What an object that only shows takes (`model`, `panel`, `effect`: fields only plain C# names) is allowed, and so is a
// write of another object's [Local] field, which a write through a reference no longer blames on the reference.
using System.Collections;
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public class Lamp : SimulatedIdentity
{
    public int lit;
    public Target other;
    public Target prefab;
    public GameObject spawned;
    public Transform lid;
    public Transform model;
    public GameObject panel;
    public GameObject effect;
    [Local] public float glow;

    // The simulation names `lid` and makes entities from `spawned`, which makes both the simulation's
    [Simulate]
    void Tick()
    {
        lit = (int)lid.position.y + other.hp;
        if (lit > 100) Instantiate(spawned);
    }

    // What it is, and what it is handed
    [View] IEnumerator Waits() { yield return null; }           // expect: PCS0508
    [On<Poke>, Local] async void Later(Poke p) { await System.Threading.Tasks.Task.Yield(); } // expect: PCS0553
    [View] void Handed(ref Target target) { }                   // expect: PCS0553
    [On<Poke>, Local] void Heard(int strength) { }              // expect: PCS0553
    [View] void Walks(CharacterController walker) { }           // expect: PCS0553

    // What would change the match
    [View] void Sends() => Send(new Poke { strength = 1 });      // expect: PCS0553
    [View] void Gives() => GiveOwnership(default);               // expect: PCS0553
    [View] void Removes() => RemoveOwnership();                  // expect: PCS0553
    [View] void Destroys() => Destroy(entity);                   // expect: PCS0553
    [View] void Finds() { foreach (var each in FindAll<Target>()) glow += each.hp; } // expect: PCS0553
    [View] void Reads() { foreach (var spark in FindAll<Spark>()) glow += spark.heat; } // a component struct's rows: plain C#
    [View] void Pushes(PurrRigidbody rb) => rb.AddForce(Vector3.up); // expect: PCS0553
    [View] void Stops(PurrRigidbody rb) { glow = rb.linearVelocity.magnitude; rb.linearVelocity = Vector3.zero; } // expect: PCS0553
    [On<Poke>, Local] void Kicks(Poke p, PurrRigidbody2D rb) => rb.AddForce(Vector2.up * p.strength); // expect: PCS0553
    [View] void Strides(PurrCharacterController walker) => walker.Move(Vector3.up); // expect: PCS0553
    [View] void Grows(PurrCharacterController walker) => walker.height = 1; // expect: PCS0553

    // What would leave Unity's objects other than the match has them
    [View] void Moves() => transform.position = Vector3.zero;   // expect: PCS0553
    [View] void Turns() => other.transform.Rotate(0, 90, 0);    // expect: PCS0553
    [View] void Lifts() => lid.localPosition = Vector3.up;      // expect: PCS0553
    [View] void Hides() => gameObject.SetActive(false);         // expect: PCS0553
    [View] void HidesOther() => other.gameObject.SetActive(false); // expect: PCS0553
    [View] void Switches() => enabled = false;                  // expect: PCS0553
    [View] void SwitchesOther() => other.enabled = false;       // expect: PCS0553
    [View] void Makes() => Instantiate(prefab);                 // expect: PCS0553
    [View] void MakesObject() => Instantiate(spawned);          // expect: PCS0553
    [On<Poke>, Local] void Copies(Poke p) => Instantiate(gameObject); // expect: PCS0553

    // A write of the simulation's field through a reference names the field
    [View] void Writes() => other.hp = 2;                       // expect: PCS0506

    // What only shows, which a view is for
    [View]
    void Shows()
    {
        glow = Mathf.Max(0, glow - Time.deltaTime);
        other.shown = lit;
        model.localPosition = new Vector3(Mathf.Sin(Time.time * 60) * glow, 0, 0);
        panel.SetActive(glow > 0);
        if (glow > 0.5f) Instantiate(effect, transform.position, Quaternion.identity);
    }
}
