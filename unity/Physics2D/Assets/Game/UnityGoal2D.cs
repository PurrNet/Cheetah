using UnityEngine;

namespace Yard2D
{
    // Goal2D's twin in plain C#
    public class UnityGoal2D : MonoBehaviour
    {
        public int enters, exits;

        void OnTriggerEnter2D(Collider2D other) => enters += 1;
        void OnTriggerExit2D(Collider2D other) => exits += 1;
    }
}
