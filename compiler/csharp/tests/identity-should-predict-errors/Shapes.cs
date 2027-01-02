using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Shapes : SimulatedIdentity
{
    public PlayerID target;
    [ShouldPredict] int WrongReturn(PlayerID player) => 1; // expect: PCS0620
    [ShouldPredict] void NoReturn(PlayerID player) { } // expect: PCS0620
    [ShouldPredict] bool NoPlayer() => target != default; // expect: PCS0620
    [ShouldPredict] bool TwoPlayers(PlayerID player, PlayerID other) => target == player; // expect: PCS0620
    [ShouldPredict] bool Number(PlayerID player, float range) => target == player; // expect: PCS0017
    [ShouldPredict] bool OfInput(PlayerID player, HeroInput input) => input.aim > 0; // expect: PCS0620
    [ShouldPredict] bool OfSession(PlayerID player, Session session) => session.server; // expect: PCS0620
    [ShouldPredict] bool ByRef(PlayerID player, ref Glow glow) => glow.power > 0; // expect: PCS0620
    [ShouldPredict] bool OfLocal(PlayerID player, [Local] Glow glow) => glow.power > 0; // expect: PCS0620
    [ShouldPredict] async PurrTask<bool> Waits(PlayerID player) { await Wait.Ticks(1); return true; } // expect: PCS0620
    [ShouldPredict] IEnumerator Routine(PlayerID player) { yield return null; } // expect: PCS0620
    [ShouldPredict, Simulate] bool Both(PlayerID player) => true; // expect: PCS0010
    [ShouldPredict, View] bool BothView(PlayerID player) => true; // expect: PCS0010
    [ShouldPredict, Local] bool IsLocal(PlayerID player) => true; // expect: PCS0620
    [ShouldPredict, Native] bool IsNative(PlayerID player) => true; // expect: PCS0009
    [ShouldPredict, ViewCall] bool IsCalled(PlayerID player) => true; // expect: PCS0554
    [ShouldPredict, Before(nameof(NoPlayer))] bool Ordered(PlayerID player) => true; // expect: PCS0620
    [ShouldPredict, WithOwnership] bool Owned(PlayerID player) => target == player; // expect: PCS0620
    [ShouldPredict] bool Generic<T>(PlayerID player) => true; // expect: PCS0620
    [ShouldPredict] bool Sent([Sender] PlayerID player) => true; // expect: PCS0027
    [ShouldPredict] bool Out(out PlayerID player) { player = default; return true; } // expect: PCS0620
}
