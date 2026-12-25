#if UNITY_STANDALONE_WIN && !UNITY_EDITOR
using UnityEngine;

namespace Identities
{
    public sealed class PoolProbe : MonoBehaviour
    {
        public int enables, disables, parents;
        void OnEnable() => enables++;
        void OnDisable() => disables++;
        void OnTransformParentChanged() => parents++;
    }
}
#endif
