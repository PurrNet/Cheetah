using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Made of the Ball prefab by a launcher's shot. It flies out for a moment, then comes home to where it was fired
    // from, and is destroyed as it arrives. `launcher` is a reference from one entity to another: who fired it.
    //
    // Home is a place it was given, not its launcher's Transform read through World: a World read of a Transform
    // by a handle from a field can be of any entity, so purrc would keep the Transform of every GameObject of the
    // match, and this game is also what shows an entity without
    // one in Unity (the Patient, the Tip, a ball's Core).
    public class Ball : SimulatedIdentity
    {
        public Entity launcher;
        public Vector3 home;
        public float outFor = 0.4f; // Seconds it flies out before turning home
        public float speed = 6;
        public float reach = 0.3f;  // How near home counts as there
        public float age;

        [Simulate]
        void Fly(Mover mover)
        {
            age += Match.deltaTime;
            if (age < outFor) return;
            Vector3 to = home - transform.localPosition;
            if (to.magnitude <= reach) Destroy(gameObject);
            else mover.velocity = to.normalized * speed;
        }

        // Every shot wants the same mesh version. Only this view ever touches the marker.
        [Local] public int built;
        [Local] public System.Collections.Generic.List<int> builds = new System.Collections.Generic.List<int>();

        [View]
        void ShowMesh()
        {
            if (built == 1) return;
            var probe = gameObject.GetComponent<Probe>();
            if (probe == null) return;
            probe.BuildMesh();
            (builds ??= new System.Collections.Generic.List<int>()).Add(probe.builds);
            built = 1;
        }
    }
}
