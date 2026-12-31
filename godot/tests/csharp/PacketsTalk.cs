using Godot;
using System.Collections.Generic;
using PurrNet.Cheetah;

// What the client sends the host beside the match and gets back from it (Session.SendPacket), copied into DemoCSharp by
// the live C# tests alone. The same two scripts send GDScript's NetPacket, so one machine hears both languages' at once.
public struct TalkPacket : IPacket
{
    public ushort Number;
    public byte[] Sound;
    public BuildKind Kind;
    public List<string> Words;
    public Vector3 At;
    public PlayerID By;
    public Player Body { get; set; }
}

public partial class PacketsTalk : Node
{
    int sent, back;
    PlayerID me;
    string wrong = "";
    readonly List<string> heard = new();   // What [Rpc]s said, beside the match (CheetahMultiplayerPeer)

    public void HearAsHost() => Session.Subscribe<TalkPacket>(Answer);
    public void HearAsClient() => Session.Subscribe<TalkPacket>(Answered);

    public override void _Ready()
    {
        Name = "Talk";
        Multiplayer.MultiplayerPeer = CheetahMultiplayerPeer.Create();
        Multiplayer.ConnectedToServer += () => Rpc(nameof(Chat), "hello");
    }

    [Rpc(MultiplayerApi.RpcMode.AnyPeer, CallLocal = true)]
    void Chat(string text)
    {
        var sender = Multiplayer.GetRemoteSenderId();
        heard.Add($"{CheetahMultiplayerPeer.GetPlayer(Multiplayer.MultiplayerPeer, sender)}: {text}");
        if (Multiplayer.IsServer() && sender != 1) RpcId(sender, nameof(Welcome), CheetahMultiplayerPeer.GetPeerId(Multiplayer.MultiplayerPeer, new PlayerID((ulong)sender)));
    }

    [Rpc]
    void Welcome(int peer) => heard.Add($"welcome {peer}");

    public override void _ExitTree()
    {
        Session.Unsubscribe<TalkPacket>(Answer);
        Session.Unsubscribe<TalkPacket>(Answered);
    }

    static void Answer(PlayerID sender, TalkPacket packet) => Session.SendPacket(packet, new List<PlayerID> { sender });

    public void Say(Player body)
    {
        if (sent >= 50 || body == null) return;
        me = body.OwnerId;
        var packet = new TalkPacket
        {
            Number = (ushort)(sent + 1), Sound = new byte[120], Kind = BuildKind.Tower, Words = new List<string> { "hé", null },
            At = new Vector3(1, 2, 3), By = me, Body = body,
        };
        System.Array.Fill(packet.Sound, (byte)packet.Number);
        if (Session.SendPacket(packet)) sent++;
    }

    void Answered(PlayerID sender, TalkPacket packet)
    {
        back++;
        if (sender == me || packet.By != me || packet.Number == 0 || packet.Number > sent + 1
            || packet.Sound.Length != 120 || packet.Sound[7] != (byte)packet.Number || packet.Kind != BuildKind.Tower
            || packet.Words.Count != 2 || packet.Words[0] != "hé" || packet.Words[1] != null || packet.At != new Vector3(1, 2, 3)
            || packet.Body == null || !packet.Body.IsOwner)
            wrong = $"number {packet.Number} of {sent} from {sender} by {packet.By}, with {packet.Body}";
    }

    public string Failure() => string.Join(", ", heard) != $"{me}: hello, welcome {me.Id}" ? "the [Rpc]s beside the match said " + string.Join(", ", heard) : wrong != "" ? "a packet came back as " + wrong : back == 0 ? $"none of {sent} packets came back" : "";
}
