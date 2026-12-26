using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Turns objects under its body off and on by its GameObject fields, none of which has a simulated class, as its twin
    // UnityGoalie2D does Unity's own (Assets/Editor/PartsSetup2D.cs): the stick on its 6th tick, which has the pad under it;
    // the stick on and the pad off on its 11th, with a sign and a UI panel elsewhere; the pad on on its 16th, and the
    // spare, saved off. Just before each it writes down its center of mass and which of the colliders a ray meets.
    public class Goalie2D : SimulatedIdentity
    {
        public GameObject stick, pad, spare, sign, panel;
        public int ticks;
        public List<float> centers = new List<float>();
        public List<float> masses = new List<float>();
        public List<int> met = new List<int>(); // which of its colliders a ray meets: 1 its own, 2 the stick, 4 the pad, 8 the spare

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 6) stick.SetActive(false);
            if (ticks == 11)
            {
                stick.SetActive(true);
                pad.SetActive(false);
                sign.SetActive(false);
                panel.SetActive(false);
            }
            if (ticks == 16)
            {
                pad.SetActive(true);
                spare.SetActive(true);
            }
            if (ticks == 5 || ticks == 10 || ticks == 15 || ticks == 20)
            {
                centers.Add(GetComponent<PurrRigidbody2D>().centerOfMass.x);
                masses.Add(GetComponent<PurrRigidbody2D>().mass);
                met.Add((Met(0) ? 1 : 0) + (Met(2) ? 2 : 0) + (Met(4) ? 4 : 0) + (Met(6) ? 8 : 0));
            }
        }

        bool Met(float x)
        {
            return Physics2D.Raycast(new Vector2(transform.position.x + x, 5), Vector2.down, 2.7f).collider != null;
        }
    }
}
