using System.Collections.Generic;
using PurrNet.Cheetah;

namespace Identities
{
    // Names the barracks' others in the Inspector, by the class above the Medic's and by the interface, and shoots
    // through those references: every fifth shot hits its mark, every tenth its patient, every twentieth each of its
    // targets. A call through the interface runs the class of the entity it names: the Medic's Hit for the Medic.
    // Every fifth shot the rookie steps forward, a method of the rookie's that moves the rookie's own transform.
    public class Sergeant : SimulatedIdentity
    {
        public Soldier squad;      // The Medic: a reference typed by the class above the object's own
        public Soldier rookie;     // A plain Soldier
        public IHittable mark;     // The Barrel, by the interface
        public IHittable patient;  // The Medic, by the interface
        public IHittable nobody;   // Names nothing, ever
        public List<IHittable> targets = new List<IHittable>(); // The Barrel and the rookie
        public int shots;
        public int marked;
        public int treated;
        public int volleys;
        public int squadHealth;    // The Medic's health as the tick started, read through the Soldier reference

        [Simulate]
        void Shoot()
        {
            shots += 1;
            if (shots % 5 == 0 && rookie != null)
                rookie.Step(0.5f);
            if (shots % 5 == 0 && mark != null)
            {
                mark.Hit(1);
                marked += 1;
            }
            if (shots % 10 == 0 && patient != null)
            {
                patient.Hit(5);
                treated += 1;
            }
            if (shots % 20 == 0)
            {
                foreach (var target in targets) target.Hit(2);
                volleys += 1;
            }
            nobody?.Hit(100);
            if (squad != null) squadHealth = squad.Previous().health;
        }
    }
}
