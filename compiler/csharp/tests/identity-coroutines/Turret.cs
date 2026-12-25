// A method called again and again that reaches more than its own fields: the handler written for it is handed what
// the method is (the entity's Transform, its Reloader, the tick's clock), and an entity made without them is said
// where it is made.

using PurrNet.Cheetah;
using UnityEngine;

namespace Arena
{
    public class Turret : SimulatedIdentity
    {
        public int age, aimed, aims;

        [Simulate] public void OnTick()
        {
            age += 1;
            if (age == 1) InvokeRepeating("Aim", 0.2f, 0.5f);
        }

        void Aim()
        {
            var reloader = GetComponent<Reloader>();
            transform.Rotate(0, 90 * Match.deltaTime, 0);
            aimed = reloader.ammo;
            aims += 1;
        }
    }
}
