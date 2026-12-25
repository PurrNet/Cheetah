// Scenes whose match roots went in a tick this machine predicted:
// a client's guess that a scene unloads (a restart, a load alone) holds the scene's copy until the server has that tick.
// A guess the server undoes takes the copy back, rather than unloading it and loading a third while the second loads;
// one the server confirms unloads it. The runner's, apart so a test can drive it with scenes of its own.

using System;
using System.Collections.Generic;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    internal sealed class HeldScenes<TRoot>
    {
        readonly List<(TRoot root, Scene scene, uint tick)> held = new List<(TRoot, Scene, uint)>();

        public int Count => held.Count;

        // A root that went in a predicted tick, `tick`, whose scene is still loaded: kept till the server has it
        public void Hold(TRoot root, Scene scene, uint tick) => held.Add((root, scene, tick));

        // A held instance still belongs to its old root, even though it has left sceneOf.
        public bool Contains(Scene scene)
        {
            foreach (var entry in held)
                if (entry.scene == scene) return true;
            return false;
        }

        // Each held scene, settled: one unloaded by another (a scene loaded alone) is forgotten; one whose root came back
        // (`back`: the match has the root again, and no scene shows it) is given to it again (`restore`); one whose tick
        // the server has (`verified`), or whose match ended, goes (`going`). The others wait.
        public void Settle(bool ended, uint verified, Func<TRoot, bool> back, Action<TRoot, Scene> restore, Action<Scene> going)
        {
            for (var i = held.Count - 1; i >= 0; i--)
            {
                var (root, scene, tick) = held[i];
                if (!scene.IsValid() || !scene.isLoaded)
                {
                    held.RemoveAt(i);
                    continue;
                }
                // Back: the guess was undone
                if (back(root))
                {
                    held.RemoveAt(i);
                    restore(root, scene);
                    continue;
                }
                if (!ended && verified < tick) continue;
                held.RemoveAt(i);
                going(scene);
            }
        }

        // A scene unloaded by another: held no more
        public void Forget(Scene scene) => held.RemoveAll(h => h.scene == scene);

        public void Clear() => held.Clear();
    }
}
