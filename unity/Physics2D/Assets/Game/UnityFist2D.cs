using UnityEngine;

namespace Yard2D
{
    // Fist2D's twin in plain C#
    public class UnityFist2D : MonoBehaviour
    {
        public int swings, rests, hits;

        void OnEnable() => swings += 1;
        void OnDisable() => rests += 1;
        void OnTriggerEnter2D(Collider2D other) => hits += 1;
    }
}
