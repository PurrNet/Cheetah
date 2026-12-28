using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Begins the next step of a runner with separateThread on, once every other script had its LateUpdate. The runner
    // adds it to itself; nobody authors one.
    [DefaultExecutionOrder(32000)]
    [AddComponentMenu("")]
    sealed class PurrStepLast : MonoBehaviour
    {
        internal PurrRunner runner;

        void LateUpdate()
        {
            if (runner != null && runner.isActiveAndEnabled) runner.BeginStep();
        }
    }
}
