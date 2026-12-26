using UnityEngine;

namespace Yard
{
    // Goal's twin in plain C#
    public class UnityGoal : MonoBehaviour
    {
        public int enters, exits;

        void OnTriggerEnter(Collider other) => enters += 1;
        void OnTriggerExit(Collider other) => exits += 1;
    }
}
