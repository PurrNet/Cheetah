using System.Collections.Generic;
using UnityEngine;

namespace Identities
{
    // A plain object of the Attic and the Loft, with the check most projects have on a HUD or a music player: there is
    // only one of it. A level whose old objects are still there as it wakes has none (LevelAgainTests.cs).
    public class Sign : MonoBehaviour
    {
        public static Sign Instance;
        public static readonly List<string> Heard = new List<string>(); // Of every one of them, in order

        public GameObject lamp; // Made as it wakes, in no scene it names: it goes where Unity puts a new object

        void Awake()
        {
            if (Instance != null && Instance != this)
            {
                Heard.Add("too many");
                Destroy(gameObject);
                return;
            }
            Heard.Add("awake");
            Instance = this;
            lamp = new GameObject("Lamp");
        }

        void Start() => Heard.Add("start");

        void OnDestroy()
        {
            if (Instance != this) return;
            Heard.Add("destroyed");
            Instance = null;
        }
    }
}
