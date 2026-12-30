using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Wakes before every other script of its scene, and says the scene's objects are about to: the match's old level goes
    // then (PurrRunner.Levels.cs). Purr's build processor puts one in each scene of a player, on a hidden object that goes
    // at once (PurrPlayerBuild.OnProcessScene); nobody authors one, and the editor's Play has none.
    [DefaultExecutionOrder(-32000)]
    [AddComponentMenu("")]
    sealed class PurrLevelWakes : MonoBehaviour
    {
        void Awake()
        {
            PurrRunner.LevelWakes(gameObject.scene);
            Destroy(gameObject);
        }
    }
}
