using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // No fields: it marks an entity, which the simulation gives and takes away as it runs (Health's commands). No
    // prefab or scene has one, so no GameObject does until its entity gets it: the class is added to the object
    // then, switched off when the entity loses it, and on again when it has it back.
    public class Poisoned : SimulatedIdentity
    {
        [Simulate]
        void Sicken(Health health)
        {
            if (health.value > 1) health.value -= 1;
        }

        // Plain C#, as a game's view code is (a sickly tint, a sound): it runs while the entity is poisoned
        void OnEnable()
        {
            Seen.poisonedOn++;
            Seen.poisonedEntity = entity;
            var health = GetComponent<Health>();
            Seen.healthAsPoisoned = health != null ? health.value : -1;
        }

        void OnDisable() => Seen.poisonedOff++;

        void Update() => Seen.poisonedUpdates++;
    }
}
