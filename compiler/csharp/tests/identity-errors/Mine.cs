// What a class brought over from Unity still holds and does, and what each message says to write instead
// (says.expected holds the advice): Unity's own messages that change what the simulation keeps, a `Destroy` in plain
// C#, the game's own MonoBehaviours, Unity's events and physics, .NET's own. (The game's own ScriptableObjects are
// the build's data, which the simulation reads: identity-assets.)

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Events;

public class Wobble : MonoBehaviour
{
    public float speed;

    public void Shake() { speed += 1; }
}

public class Mine : SimulatedIdentity
{
    public int charge = 3;
    // An array with no length said is a list: nothing is said of it
    public float[] weights;
    // The game's own scripts look like its state, and the simulation keeps none of them: said where each is
    // declared, and not of Unity's own (a sound), nor of one marked as this machine's
    public Wobble wobble; // expect: PCS0910
    [Local] public Wobble shown;
    public AudioSource sound;
    public UnityEvent onBoom;
    public Mine other;

    // As the entity is made, and as it goes: the simulation's EarlySpawned and Destroyed
    void Awake() { charge = 5; } // expect: PCS0506
    void Start() { charge = 6; } // expect: PCS0506
    void OnEnable() { charge = 7; } // expect: PCS0506
    void OnDestroy() { charge = 0; } // expect: PCS0506
    // Every frame: a [Simulate] method, or a [Command] for what the player asks
    void Update() { charge += 1; } // expect: PCS0506
    // ...and after every frame's: a [Simulate] method, run after every Update of the tick
    void LateUpdate() { charge += 2; } // expect: PCS0506
    // Unity's physics: a touch the simulation has to find itself, and never a [Command]
    void OnTriggerEnter(Collider touched) // expect: PCS0909
    {
        charge -= 1; // expect: PCS0506
        Destroy(gameObject); // expect: PCS0532
    }
    void OnCollisionEnter(Collision hit) => sound.Play(); // expect: PCS0909
    // A `Destroy` of what the simulation keeps, in plain C#
    void OnBecameInvisible() { Destroy(gameObject); } // expect: PCS0532
    void OnMouseDown() { Destroy(this); } // expect: PCS0532
    // A click is what this machine asks for: a [Command]
    void OnMouseUp() { charge = 1; } // expect: PCS0506
    public void Defuse() { Destroy(other.gameObject); } // expect: PCS0532
    public void Clear() { Destroy(other); } // expect: PCS0532
    // Unity's own object destroyed in plain C# is Unity's business
    public void Hush() { Destroy(sound); }

    [Simulate]
    void Tick()
    {
        // What the simulation would be handed of them: refused as a set from what Unity answers, in the words of
        // what each is
        charge += (int)wobble.speed; // expect: PCS0542
        charge += GetComponent<Wobble>() != null ? 1 : 0; // expect: PCS0542
        // (a UnityEvent's listener the simulation calls is a method of a simulated class's: identity-events-unity)
        onBoom.AddListener(wobble.Shake); // expect: PCS0108
        charge += Physics.queriesHitTriggers ? 1 : 0; // expect: PCS0533
        charge += System.IO.File.Exists("x") ? 1 : 0; // expect: PCS0200
    }

    [On<Events.Destroyed>]
    void End(Events.Destroyed destroyed) { charge = 0; }
}
