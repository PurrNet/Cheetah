using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // What else a shot hits: an IHittable that is no Soldier. A hit knocks it up by what hit it: its own transform,
    // moved by a method another object calls (the Sergeant, through the interface)
    public class Barrel : SimulatedIdentity, IHittable
    {
        public int hp = 20;
        public int dents;

        public int Left => hp;

        public void Hit(int by)
        {
            hp -= by;
            dents += 1;
            transform.localPosition += new Vector3(0, by, 0);
        }
    }
}
