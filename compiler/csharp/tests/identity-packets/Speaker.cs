// Packets, what players' machines send each other outside the match (Session.SendPacket): no part of the simulation. A
// struct that is an IPacket is in none of the match's code, whatever its fields are, and neither is the [Local] number a
// sender counts them by, of a type the match has none of. So changing a packet leaves two builds the same game.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct VoiceFrame : IPacket
{
    public ushort sequence;
    public byte[] data;
    public List<string> words;
    public Speaker by;
}

public class Speaker : SimulatedIdentity
{
    public int health = 5;
    [Local] ushort sequence;
    [Local] uint heard;

    void OnEnable() => Session.Subscribe<VoiceFrame>(Heard);
    void OnDisable() => Session.Unsubscribe<VoiceFrame>(Heard);

    void Heard(PlayerID sender, VoiceFrame frame) => heard += (uint)frame.data.Length;

    [Simulate]
    void Tick() => health -= 1;

    [View]
    void Talk()
    {
        if (health > 0)
            Session.SendPacket(new VoiceFrame { sequence = sequence++, data = new byte[] { 1, 2 }, by = this });
    }
}

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Speaker());
}
