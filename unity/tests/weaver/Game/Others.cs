// The fixture's smaller classes: one with nothing in it, one whose fields no plain code of this assembly reads, one
// whose attributes are in its source already, and a plain script that reads another class's field and asks an Entity
// for its components.

using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    // No field, no code: it marks an entity. Its facts need a Body and Box2D's, as code reaching its PurrRigidbody2D would
    public class Tag : SimulatedIdentity
    {
    }

    // The simulation's alone here: another assembly's plain code reads `value` (Weaver.Other's Hud)
    public class Quiet : SimulatedIdentity
    {
        public int value;
        public float rate;
        public PurrNet.Cheetah.Builtins.Random dice; // The API's struct, the game's own of its size: stored whole
        public Navigation.NavMesh nav;               // ...and one that holds lists: each of its fields, by its name

        [Simulate]
        void Tick()
        {
            value += 1;
        }

        // The simulation asks it, and no plain code does: what it reads costs the frame nothing
        [ShouldPredict]
        bool Wanted(PurrNet.PlayerID player) => value > 0 && IsSlow();

        bool IsSlow() => rate < 2;
    }

    // What the post-processor writes is in the source already: it is not written twice
    [DisallowMultipleComponent]
    [RequireComponent(typeof(Body))]
    public class Sourced : SimulatedIdentity
    {
        public int kept;

        [Simulate]
        void Keep(Body body)
        {
            kept = body.hits;
        }
    }

    // A component that is a struct: the simulation's alone, with no GameObject's class
    public struct Armor : IComponent
    {
        public int plates;
    }

    // A script that is no simulated class reads one's field: plain code as any other
    public class Watcher : MonoBehaviour
    {
        public Sourced watched;
        public int last;
        public Entity asked;
        public Body askedBody;
        public bool askedHas, askedTagged, askedArmored;
        public Armor armor;

        void Update()
        {
            last = watched.kept;
        }

        // An Entity's own questions, in plain C#: of a simulated class, and of a component that is a struct
        public void Ask()
        {
            askedBody = asked.GetComponent<Body>();
            askedHas = asked.HasComponent<Body>();
            askedTagged = asked.TryGetComponent<Tag>(out var tag) && tag != null;
            armor = asked.GetComponent<Armor>();
            askedArmored = asked.TryGetComponent<Armor>(out var again) && again.plates == armor.plates && asked.HasComponent<Armor>();
        }

        // ...which a method that takes the type leaves to its caller: as written
        public static bool Has<T>(Entity of) where T : IComponent => of.HasComponent<T>();
    }
}
