using System.Collections.Generic;
using UnityEngine;

namespace Identities
{
    // Plain code of the Chick prefab's: its root's names its beak, and its beak's names the root, as dragged in the
    // Inspector (Assets/Editor/HatcherySetup.cs)
    public class Twig : MonoBehaviour
    {
        public Transform at;
        public List<GameObject> those = new List<GameObject>();
    }
}
