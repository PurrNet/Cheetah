using System.Collections.Generic;
using UnityEngine;

namespace Yard2D
{
    // Goalie2D's twin in plain C#, of Unity's own body and colliders.
    public class UnityGoalie2D : MonoBehaviour
    {
        public GameObject stick, pad, spare, sign, panel;
        public int ticks;
        public List<float> centers = new List<float>();
        public List<float> masses = new List<float>();
        public List<int> met = new List<int>(); // which of its colliders a ray meets: 1 its own, 2 the stick, 4 the pad, 8 the spare

        void FixedUpdate()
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
                centers.Add(GetComponent<Rigidbody2D>().centerOfMass.x);
                masses.Add(GetComponent<Rigidbody2D>().mass);
                met.Add((Met(0) ? 1 : 0) + (Met(2) ? 2 : 0) + (Met(4) ? 4 : 0) + (Met(6) ? 8 : 0));
            }
        }

        bool Met(float x)
        {
            return Physics2D.Raycast(new Vector2(transform.position.x + x, 5), Vector2.down, 2.7f).collider != null;
        }
    }
}
