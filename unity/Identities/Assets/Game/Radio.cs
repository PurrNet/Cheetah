using UnityEngine;

namespace Identities
{
    // A plain script beside the simulated managers of the Core prefab, which keeps its own object as they do: Unity's
    // business alone, that a match says nothing of
    public class Radio : MonoBehaviour
    {
        void Awake()
        {
            transform.SetParent(null);
            DontDestroyOnLoad(gameObject);
        }
    }
}
