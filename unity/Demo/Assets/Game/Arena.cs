using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.SceneManagement;

// The scene's one arena: each player who joins gets a body of their own, one who leaves takes it with them, and
// Restart (a command, run on every machine at one tick) loads the scene again: everything is where it began, and each
// player joins the new arena, which gives them a body again.
public class Arena : SimulatedIdentity
{
    public Player playerPrefab;
    public int joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        foreach (var theirs in FindAll<Player>())
            if (theirs.owner == e.player) return; // They came back, and still have it

        var at = Corner(joined);
        var body = Instantiate(playerPrefab, at, Quaternion.LookRotation(new Vector3(-at.x, 0, -at.z)));
        body.GiveOwnership(e.player);
        body.number = joined;
        body.home = at;
        joined++;
    }

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        foreach (var body in FindAll<Player>())
            if (body.owner == e.player) Destroy(body.gameObject);
    }

    [Command]
    public void Restart([Sender] PlayerID sender = default) => SceneManager.LoadScene(SceneManager.GetActiveScene().buildIndex);

    // The four corners a body starts in, in the order players join
    static Vector3 Corner(int i)
    {
        float x = i % 2 == 0 ? -9 : 9;
        float z = (i / 2) % 2 == 0 ? -5 : 5;
        return new Vector3(x, 1, z);
    }
}
