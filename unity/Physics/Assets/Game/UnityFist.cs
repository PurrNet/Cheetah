using UnityEngine;

namespace Yard
{
    // Fist's twin in plain C#
    public class UnityFist : MonoBehaviour
    {
        public int swings, rests, hits;

        void OnEnable() => swings += 1;
        void OnDisable() => rests += 1;
        void OnTriggerEnter(Collider other) => hits += 1;
    }
}
