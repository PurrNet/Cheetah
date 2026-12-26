using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;
using Button = UnityEngine.UI.Button;

public class Hud : MonoBehaviour
{
    public Round round;
    public Text line;
    public Text scores;
    public Button ready;
    public Button host;
    public InputField code;
    public Button join;

    void Awake()
    {
        ready.onClick.AddListener(() => Mine()?.Ready());
        host.onClick.AddListener(() => Session.Open());
        join.onClick.AddListener(() => Session.Join(code.text));
    }

#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
    static Shover[] Players => FindObjectsByType<Shover>();
#else
    static Shover[] Players => FindObjectsByType<Shover>(FindObjectsSortMode.None);
#endif

    static Shover Mine()
    {
        foreach (var p in Players)
            if (p.isOwner) return p;
        return null;
    }

    void Update()
    {
        var text = "";
        foreach (var p in Players)
            text += $"Player {p.player}: {p.coins}{(p.ready ? " ready" : "")}\n";
        scores.text = text;
        line.text = round.state switch
        {
            RoundState.Playing => $"{round.secondsLeft}",
            RoundState.Over => $"Player {round.winner} won with {round.winnersCoins}",
            _ => "Press Ready",
        };
        ready.gameObject.SetActive(round.state != RoundState.Playing);
    }
}
