using UnityEngine;
using PurrNet.Cheetah;

// Local lifecycle handlers on a SimulatedIdentity: Spawned, Destroyed, Shown, Hidden (predicted & verified,
// with or without parameter) all lower as plain-C# views with [Embed] taps scoped `with Fighter`.
public class Fighter : SimulatedIdentity
{
    public int hp = 10;
    public GameObject flash;
    [Local] public int seen;

    [On<Hit>]
    void Take(Hit h) { hp -= h.amount; }

    [On<Events.Spawned>, Local]
    void OnSpawned()
    {
        seen += 1;
        flash.SetActive(true);
    }

    [On<Events.Destroyed>, Local]
    void OnDestroyed(Events.Destroyed e)
    {
        seen -= 1;
        flash.SetActive(false);
    }

    [On<Events.Shown>, Local, Verified]
    void OnShownVerified()
    {
        seen += 10;
    }

    [On<Events.Hidden>, Local]
    void OnHidden([Verified] in Events.Hidden h)
    {
        seen -= 10;
    }

    [On<Events.Hidden>, Local]
    void OnHiddenNow()
    {
        flash.SetActive(false);
    }
}
