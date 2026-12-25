// Unity's SceneManager in simulated code: each load is a request the match takes at the
// end of the tick, on every machine. The restart and the next level as Unity's tutorials write them, a scene by name
// and by index, beside the others and unloaded, and a coroutine that waits for its load. The arena's PlayerJoined is
// heard again by the arena of the scene loaded alone, and the coroutine it starts is the arena's (handed its
// component), so it ends as a load alone unloads the arena, as Unity's ends with its object.

using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Arena());
}

public class Arena : SimulatedIdentity
{
    public int joined;
    public int level;
    public static int waves;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        joined++;
        StartCoroutine(Waves());
    }

    // Names nothing of its object, and is still the arena's
    IEnumerator Waves()
    {
        while (true)
        {
            waves++;
            yield return new WaitForSeconds(1);
        }
    }

    [Command]
    public void Restart([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex);

    [Command]
    public void Again([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().name);

    [Command]
    public void Next([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex + 1);

    [Command]
    public void Menu([Sender] PlayerID sender = default) => SceneManager.LoadScene("Menu");

    [Command]
    public void Level([Sender] PlayerID sender = default) => SceneManager.LoadScene(level);

    [Command]
    public void ShowHud([Sender] PlayerID sender = default) => SceneManager.LoadScene("Hud", LoadSceneMode.Additive);

    [Command]
    public void HideHud([Sender] PlayerID sender = default) => SceneManager.UnloadSceneAsync("Hud");

    [Command]
    public void Later([Sender] PlayerID sender = default) => StartCoroutine(Load());

    IEnumerator Load()
    {
        var op = SceneManager.LoadSceneAsync("Level2");
        yield return op;
        yield return SceneManager.LoadSceneAsync(2, LoadSceneMode.Additive);
    }
}
