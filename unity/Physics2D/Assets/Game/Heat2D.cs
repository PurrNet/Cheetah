using UnityEngine;

namespace Yard2D
{
    // This machine's own, which clips of the Looks2D scene change
    public class Heat2D : MonoBehaviour
    {
        public enum Mood { Calm, Cross, Wild }

        public float heat;
        public bool lit;
        public Mood mood;
    }
}
