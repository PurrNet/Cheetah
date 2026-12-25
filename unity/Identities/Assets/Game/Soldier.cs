using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A class others derive from (Medic.cs): its fields are on every Medic's entity too, as its Soldier component, and
    // its Drill runs for each Soldier that isn't a Medic, and inside the Medic's own as base.Drill()
    public class Soldier : SimulatedIdentity, IHittable
    {
        public int health = 50;
        public int drills;
        public int hits;
        public int lost;              // What the hits took, less its armor

        [Local] public int salutes;   // Plain C# writes it, and the view reads it
        [Local] public int returned;  // The view writes it from `salutes`, and plain C# reads it

        public int Left => health;

        [Simulate]
        protected virtual void Drill()
        {
            drills += 1;
        }

        public virtual void Hit(int by)
        {
            var taken = by - Armor();
            health -= taken;
            lost += taken;
            hits += 1;
        }

        // A step forward, which the Sergeant orders: its own transform, moved by a method another object calls
        public void Step(float by) => transform.localPosition += new Vector3(0, 0, by);

        // None for a Soldier. A class under it may have its own: the tests add the Medic's while the game plays
        // (Assets/Tests/Editor/LiveTests.Kin.cs), and it goes into the match with no script loaded
        protected virtual int Armor() => 0;

        // This machine's alone, each frame
        [View]
        void Return()
        {
            returned = salutes + 1;
        }
    }
}
