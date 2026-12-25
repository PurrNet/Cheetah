using System.Collections;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public enum RoundState { Waiting, Playing, Over }

public struct RoundOver : IEvent
{
    public PlayerID winner;
    public int coins;
}

// Makes the players, starts a round once everyone is ready, scatters the coins and says who won
public class Round : SimulatedIdentity
{
    public Shover playerPrefab;
    public Coin coinPrefab;
    public int length = 12;
    public float half = 7;
    public RoundState state;
    public int secondsLeft;
    public int rounds;
    public int joined;
    public PlayerID winner;
    public int winnersCoins;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        var point = new Vector3(joined % 2 == 0 ? -4 : 4, 1.1f, joined % 4 < 2 ? -3 : 3);
        var body = Instantiate(playerPrefab, point, Quaternion.identity);
        body.player = e.player;
        body.spawnPoint = point;
        body.GiveOwnership(e.player);
        joined++;
    }

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        foreach (var body in FindAll<Shover>())
            if (body.player == e.player) Destroy(body.gameObject);
    }

    [Simulate]
    void Begin()
    {
        if (state == RoundState.Playing) return;
        var players = FindAll<Shover>().ToList();
        if (players.Count == 0 || players.Any(p => !p.ready)) return;
        foreach (var body in players)
        {
            body.coins = 0;
            body.ready = false;
            body.Home();
        }
        state = RoundState.Playing;
        rounds++;
        StartCoroutine(Play());
    }

    IEnumerator Play()
    {
        for (secondsLeft = length; secondsLeft > 0; secondsLeft--)
        {
            for (int i = 0; i < 2; i++)
                Instantiate(coinPrefab, new Vector3(Random.Range(-half, half), 0.6f, Random.Range(-half, half)), Quaternion.identity);
            yield return new WaitForSeconds(1);
        }

        var best = FindAll<Shover>().OrderByDescending(p => p.coins).FirstOrDefault();
        if (best != null)
        {
            winner = best.player;
            winnersCoins = best.coins;
        }
        foreach (var coin in FindAll<Coin>()) Destroy(coin.gameObject);
        state = RoundState.Over;
        Match.Send(new RoundOver { winner = winner, coins = winnersCoins });
    }
}
