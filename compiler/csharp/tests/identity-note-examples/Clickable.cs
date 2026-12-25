using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Clickable : SimulatedIdentity
{
    // A command comes from a player, and says who may send it: here anyone, who is handed to it
    // command() (PlayerID sender, with Clickable)
    [Command]
    public void Poison([Sender] PlayerID sender = default) => AddComponent<Poisoned>();

    // command() (PlayerID sender, with Clickable)
    [Command]
    public void Cure([Sender] PlayerID sender = default) => RemoveComponent<Poisoned>();

    void OnMouseDown() { if (HasComponent<Poisoned>()) Cure(); else Poison(); }    // Unity's: plain C#
}
