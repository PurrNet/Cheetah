using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Plain C# beside a simulated class, as a game's view code is: what Unity's own messages saw of the object's
    // entity and of its classes' fields, kept for the tests to read. On the Ball prefab it says whether a spawned
    // object knew its entity, stood where the simulation put it and had the simulation's values in its fields by the
    // time it woke; on the scene's Patient, that a scene's object wakes before the match has it and knows its entity
    // and its values from its first Update on.
    public class Probe : MonoBehaviour
    {
        public int awakes, enables, disables, updates, updatesWithEntity;
        public Entity awakeEntity, enableEntity, disableEntity;
        public Vector3 awakePosition, enablePosition;

        // The simulation's fields, read as any field is: the ball's launcher and its Mover's velocity as it woke,
        // its age each Update (which only grows while it flies), a Health's value each Update
        public Entity awakeLauncher, enableLauncher;
        public Vector3 awakeVelocity;
        public float age;
        public int ageWentBack;
        public int health;
        public int enableBuilt, disableBuilt, builds;
        public bool enabledWithList;
        public Mesh mesh;

        public void BuildMesh()
        {
            builds++;
            if (mesh == null) mesh = new Mesh();
            mesh.vertices = new[] { Vector3.zero, Vector3.right, Vector3.up };
            mesh.triangles = new[] { 0, 1, 2 };
        }

        SimulatedIdentity identity;
        Ball ball;
        Mover mover;
        Health healthOf;

        void Awake()
        {
            identity = GetComponent<SimulatedIdentity>();
            ball = GetComponent<Ball>();
            mover = GetComponent<Mover>();
            healthOf = GetComponent<Health>();
            awakes++;
            awakeEntity = identity.entity;
            awakePosition = transform.localPosition;
            if (ball != null) awakeLauncher = ball.launcher;
            if (mover != null) awakeVelocity = mover.velocity;
        }

        void OnEnable()
        {
            enables++;
            enableEntity = identity.entity;
            enablePosition = transform.localPosition;
            if (ball != null)
            {
                enableBuilt = ball.built;
                enabledWithList = ball.builds != null;
                enableLauncher = ball.launcher;
                age = ball.age; // A pooled object's next flight starts young again
            }
        }

        void OnDisable()
        {
            if (ball != null) disableBuilt = ball.built;
            if (mesh != null)
            {
                Destroy(mesh);
                mesh = null;
            }
            disables++;
            disableEntity = identity.entity;
        }

        void Update()
        {
            updates++;
            if (identity.entity != default) updatesWithEntity++;
            if (ball != null)
            {
                if (ball.age < age) ageWentBack++;
                age = ball.age;
            }
            if (healthOf != null) health = healthOf.value;
        }
    }
}
