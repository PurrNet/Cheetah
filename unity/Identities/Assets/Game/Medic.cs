using PurrNet.Cheetah;

namespace Identities
{
    // A Soldier that heals itself up to forty and takes a point less of each hit: its Drill and Hit are the ones that
    // run for its entity, through a Soldier's reference and an IHittable's alike. The scene's Medic has a health of 30
    // set in the Inspector over the Soldier's 50, on the Medic's one script.
    public class Medic : Soldier
    {
        public int healed;

        [Local] public int bandages;  // Plain C# writes it, and the view reads it: a [Local] field below the Soldier's
        [Local] public int counted;

        [Simulate]
        protected override void Drill()
        {
            base.Drill();
            if (health < 40)
            {
                health += 1;
                healed += 1;
            }
        }

        public override void Hit(int by)
        {
            base.Hit(by - 1);
        }

        [View]
        void Count()
        {
            counted = bandages * 2;
        }
    }
}
