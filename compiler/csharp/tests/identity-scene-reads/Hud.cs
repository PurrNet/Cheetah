// What the match's scenes are, read in simulated code as Unity reads them: the active
// scene's name and index, compared, kept in a local, how many scenes the match has, the one at an index and by name,
// and the match's time since a scene was loaded alone. Each reads SceneLoads, by the bake's names (a stub here: scenes.purr),
// which a method that reads them is handed, and each method that calls one, as the clock is.

using System.Collections;
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Hud());
}

public class Hud : SimulatedIdentity
{
    public int level, scenes, shops, builds;
    public bool inArena, shopOpen, sameAsFirst;
    public float since;
    public UnityEngine.SceneManagement.Scene entered;   // a scene kept in a field, the match's and rolled back with it (PurrNet.Cheetah has a Scene too)
    public List<UnityEngine.SceneManagement.Scene> visited = new List<UnityEngine.SceneManagement.Scene>();   // ...and those it has been in

    [Simulate]
    void OnTick()
    {
        level = SceneManager.GetActiveScene().buildIndex;
        inArena = SceneManager.GetActiveScene().name == "Arena";
        scenes = SceneManager.sceneCount;
        builds = SceneManager.sceneCountInBuildSettings;
        shopOpen = SceneManager.GetSceneByName("Shop").isLoaded;
        var first = SceneManager.GetSceneAt(0);
        sameAsFirst = first == SceneManager.GetActiveScene() && first.IsValid();
        since = Match.timeSinceLevelLoad;
        if (!entered.IsValid()) entered = SceneManager.GetActiveScene();
        if (!visited.Contains(entered)) visited.Add(entered);
        Count();
    }

    // A helper is handed the scenes by the method that calls it
    void Count()
    {
        shops = 0;
        for (int i = 0; i < SceneManager.sceneCount; i++)
            if (SceneManager.GetSceneAt(i).path.EndsWith("Shop.unity")) shops++;
    }

    // ...and a load of the scene by what was read: the one after the active scene, and the second one the match has
    [Command]
    public void Next([Sender] PlayerID sender = default)
    {
        if (SceneManager.GetActiveScene().buildIndex + 1 < SceneManager.sceneCountInBuildSettings)
            SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex + 1);
        else
            SceneManager.UnloadSceneAsync(SceneManager.GetSceneAt(1));
    }
}
