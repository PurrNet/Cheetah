using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // While a Session.Open() or Session.Join() asked in a menu waits for the first level (PurrRunner.AskEarly): says so
    // where no level comes, since nothing else would.
    sealed class PurrEarlyAsk : MonoBehaviour
    {
        const float Seconds = 5f; // With no scene on its way
        float waited;

        void Update()
        {
            var asked = PurrRunner.AskedEarly;
            if (asked == null || waited > Seconds)
            {
                if (asked == null) Destroy(gameObject);
                return;
            }
            waited = PurrRunner.SceneLoading() ? 0f : waited + Mathf.Min(Time.unscaledDeltaTime, 0.25f);
            if (waited > Seconds)
            {
                Debug.LogWarning($"Purr: {asked}() is waiting for a level: no scene with simulated objects is loaded, so there is no match yet. Load one with SceneManager.LoadScene, or call Session.Leave() to stop waiting.");
            }
        }
    }
}
