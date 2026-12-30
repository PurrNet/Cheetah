using System.Collections.Generic;
using UnityEngine;
using UnityEngine.LowLevel;
using UnityEngine.PlayerLoop;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    // A level that takes the place of what is open: one the match loads alone (the level again, or the next), the one a
    // joined or a loaded match plays, the one a menu gives way to. As where Unity loads a scene alone, the old objects are
    // gone before the new ones wake, so an "only one of me" check in a script's Awake finds none before it.
    //
    // The new level is loaded beside the old one, which is up meanwhile with its camera and its lights. The old one's
    // objects are destroyed as the new one's are about to wake, in the same frame, so none is drawn with neither; its
    // scene, empty by then, is unloaded after. A player's scenes say when they wake (PurrLevelWakes). The editor's files
    // have nothing to say it, and it calls OnProcessScene after Awake: there the new level is held, read, and let go right
    // after the old one's objects went, before the step of Unity's loop that wakes it (WakeFirst).
    //
    // Not where a network loads the scenes (IPurrNetworkScenes): it says when each comes and goes.
    public sealed unsafe partial class PurrRunner
    {
        bool firstHeld; // Scenes of sceneLoads don't wake yet, by this runner's doing (HoldFirst)
        bool keptForFirst; // Scenes of scenesKept are there for the match's first scene to take their place
        readonly List<Scene> scenesCleared = new List<Scene>(); // Of scenesKept: their objects are gone
        readonly HashSet<GameObject> levelStays = new HashSet<GameObject>();

        // Whether the match shows no scene of its own and one is loading: what is open stays up till that one wakes
        bool FirstLoads()
        {
            foreach (var root in sceneOf.Keys)
            {
                if (!root.local) return false;
            }
            foreach (var load in sceneLoads)
            {
                if (Wanted(load.root)) return true;
            }
            return false;
        }

        bool Wanted(SceneRoot root) => !root.local && sceneRoots.ContainsKey(root);

        // A load begun for a root that a rollback took back is the one of the root it put in its place, of the same scene
        bool TakesLoad(SceneRoot root, string path)
        {
            for (var i = 0; i < sceneLoads.Count; i++)
            {
                var (its, of, loading) = sceneLoads[i];
                if (of != path || its.local != root.local || sceneRoots.ContainsKey(its)) continue;
                sceneLoads[i] = (root, of, loading);
                return true;
            }
            return false;
        }

        // The server may still take back the tick that let the old level go, which is whole till it has it (scenesHeld):
        // the next is loaded meanwhile, and wakes then. One no root wants any more isn't held: Unity loads none after it
        void HoldFirst()
        {
            var holds = networkNow is not IPurrNetworkScenes && FirstLoads() && HoldsYet();
            if (holds || firstHeld) LetWake(holds);
        }

#if UNITY_EDITOR
        struct WakeLevel { } // The step's name in Unity's loop

        AsyncOperation firstLet; // The first scene's, once its old one is cleared: Unity wakes it in this frame
        int firstRead; // Frames in a row it was read, and waited

        bool HoldsYet()
        {
            var first = FirstLoad();
            return first != null && first != firstLet && StepIn();
        }

        AsyncOperation FirstLoad()
        {
            foreach (var load in sceneLoads)
            {
                if (Wanted(load.root)) return load.loading;
            }
            return null;
        }

        // Each frame, right before Unity wakes the scenes it has read. One it read in this very frame wakes in the next,
        // so the old level stays till the new one waited some
        void WakeFirst()
        {
            if (!firstHeld || scenesHeld.Count > 0 || !FirstLoads()) return;
            var first = FirstLoad();
            firstRead = first.progress >= 0.9f ? firstRead + 1 : 0;
            if (firstRead < 3) return;
            firstRead = 0;
            firstLet = first;
            ClearOld();
            LetWake(false);
        }

        // Whether Unity's loop has the step: a script may set the loop anew at any time
        static bool StepIn()
        {
            var loop = PlayerLoop.GetCurrentPlayerLoop();
            for (var i = 0; loop.subSystemList != null && i < loop.subSystemList.Length; i++)
            {
                if (loop.subSystemList[i].type != typeof(EarlyUpdate) || loop.subSystemList[i].subSystemList == null) continue;
                var steps = new List<PlayerLoopSystem>(loop.subSystemList[i].subSystemList);
                if (steps.Exists(one => one.type == typeof(WakeLevel))) return true;
                var at = steps.FindIndex(one => one.type == typeof(EarlyUpdate.UpdatePreloading));
                if (at < 0) return false;
                steps.Insert(at, new PlayerLoopSystem { type = typeof(WakeLevel), updateDelegate = () => { if (current != null) current.WakeFirst(); } });
                loop.subSystemList[i].subSystemList = steps.ToArray();
                PlayerLoop.SetPlayerLoop(loop);
                return true;
            }
            return false;
        }
#else
        bool HoldsYet() => scenesHeld.Count > 0;
#endif

        void LetWake(bool holds)
        {
            firstHeld = holds;
            foreach (var load in sceneLoads)
            {
                if (load.loading != null && !load.loading.isDone) load.loading.allowSceneActivation = !holds || !Wanted(load.root);
            }
        }

        // `scene` is loaded in a player, and its objects are about to wake
        internal static void LevelWakes(Scene scene)
        {
            if (current != null && !current.waitingNow) current.TakePlace(scene);
        }

        void TakePlace(Scene scene)
        {
            if (networkNow is IPurrNetworkScenes || !FirstLoads()) return;
            foreach (var load in sceneLoads)
            {
                if (load.path != scene.path) continue;
                if (Wanted(load.root)) ClearOld();
                return;
            }
        }

        // Destroys what the scenes going have
        void ClearOld()
        {
            foreach (var menu in menuScenes)
            {
                if (menu.IsValid() && menu.isLoaded && !sceneOf.ContainsValue(menu) && !sceneUnloads.Contains(menu) && !scenesKept.Contains(menu)) scenesKept.Add(menu);
            }
            foreach (var old in scenesKept) Clear(old);
        }

        // What shows something of the match as it is now, or of this machine's local code, goes on in the scene that comes
        // (LetKeptGo), and so does this runner where it is under an object of `old`
        void Clear(Scene old)
        {
            if (!old.IsValid() || !old.isLoaded || scenesCleared.Contains(old)) return;
            scenesCleared.Add(old);
            Stay(shown);
            Stay(shownLocal);
            levelStays.Add(transform.root.gameObject);
            var tops = old.GetRootGameObjects(); // (One's OnDestroy may destroy another, or load a scene)
            foreach (var top in tops)
            {
                if (top != null && !levelStays.Contains(top)) DestroyImmediate(top);
            }
            levelStays.Clear();
        }

        void Stay(Dictionary<PurrEntityId, PurrEntity> byId)
        {
            foreach (var view in byId.Values)
            {
                if (OnItsOwn(view)) levelStays.Add(view.gameObject);
            }
        }

        // Whether a view is at the top of its scene by the match's doing, not by its scene's file: (A part of a prefab's
        // instance the match put at the top is the match's alone, as the instance is)
        static bool OnItsOwn(PurrEntity view) =>
            view != null && (!view.Authored || !ReferenceEquals(view.HomeInstance, null)) && view.transform.parent == null;

        // What scenes that went were kept for comes no more (the match loaded nothing in the end): they go now
        void KeptForNone()
        {
            if (!keptForFirst || FirstLoads()) return;
            keptForFirst = false;
            toUnload.AddRange(scenesKept);
            scenesKept.Clear();
        }
    }
}
