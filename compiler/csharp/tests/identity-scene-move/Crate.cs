// `SceneManager.MoveGameObjectToScene` in simulated code: the match's object goes to another of its scenes, so the unload
// of the one it left passes it by. Its own object, another's, and one spawned just before; the scene by name, kept in a
// local, the active one; from a method and from a helper it calls, each handed the match's scenes. What Unity's side is
// told: a Crate, and the Barrel that is one, can be in another scene than their own (`movesScene`), and a Shelf, which
// a Crate takes under it, wherever it was in its scene, can come to be under what isn't its scene's (`taken`).

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Crate());
}

public class Crate : SimulatedIdentity
{
    public Crate other;

    [Command]
    public void Carry([Sender] PlayerID sender = default)
    {
        SceneManager.MoveGameObjectToScene(gameObject, SceneManager.GetSceneByName("Arena"));
        if (other != null) SceneManager.MoveGameObjectToScene(other.gameObject, SceneManager.GetActiveScene());
        Bring(other);
    }

    [Command]
    public void Take(Shelf shelf, [Sender] PlayerID sender = default)
    {
        if (shelf != null) shelf.transform.SetParent(transform);
    }

    void Bring(Crate one)
    {
        var to = SceneManager.GetActiveScene();
        if (one != null && to.IsValid()) SceneManager.MoveGameObjectToScene(one.transform.gameObject, to);
    }
}
