// The scene is not in Build Settings (the project starts in Actions), so it is opened by its path, as an editor can
#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

// Inactive objects a simulated field is set to or a search finds, in a game whose simulated code turns nothing off: in the
// match, off
public class ReserveTests
{
    static IEnumerator Until(Func<bool> so, string what)
    {
        for (var until = Time.realtimeSinceStartup + 30; !so();)
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail("waited for " + what + ": " + PurrRunner.current?.message);
            yield return null;
        }
    }

    static bool Shown(Component item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

    [UnityTest]
    public IEnumerator AnInactiveObjectAFieldIsSetToOrASearchFindsIsInTheMatchOff()
    {
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Reserve.unity", new LoadSceneParameters(LoadSceneMode.Single));
        var front = GameObject.Find("Front").GetComponent<Reserve>();
        Reserve back = front.next, spare = null;
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
        foreach (var each in Object.FindObjectsByType<Reserve>(FindObjectsInactive.Include))
#else
        foreach (var each in Object.FindObjectsByType<Reserve>(FindObjectsInactive.Include, FindObjectsSortMode.None))
#endif
            if (each.name == "Spare") spare = each;
        Assert.IsNotNull(spare, "the scene has Spare, which no field is set to");
        yield return Until(() => front.ticks > 20 && back.calls > 20, "Front to tick, and its calls of Back to show");
        Assert.AreEqual(1, front.started);
        Assert.AreEqual((0, 0), (front.nextTicks, front.nextStarted), "Back's [Simulate] and Spawned, which never run");
        Assert.AreEqual((0, 0), (back.ticks, back.started));
        Assert.AreEqual(9, front.markAt, "the place of Mark, inactive and empty, under a plain object");
        Assert.AreEqual(1, front.on, "the search leaves out what is off");
        Assert.AreEqual(3, front.all, "...and one that includes it finds Back and Spare, as Unity's does");
        yield return Until(() => Shown(back) && Shown(spare), "Back and Spare to be the match's");
        Assert.IsFalse(back.gameObject.activeSelf, "Back stays inactive in Unity");
        Assert.IsFalse(front.mark.gameObject.activeSelf, "...and so does Mark");
        Assert.IsFalse(spare.gameObject.activeSelf, "...and Spare");
        Assert.AreEqual((0, 0), (spare.ticks, spare.started), "...whose methods don't run");
        Object.Destroy(PurrRunner.current.gameObject);
        yield return null;
    }
}
#endif
