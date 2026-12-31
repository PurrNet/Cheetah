using Godot;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Runs the code a game has for Godot's own multiplayer (<c>[Rpc]</c>, <c>MultiplayerSpawner</c>,
    /// <c>MultiplayerSynchronizer</c>) between the players of a match: set it where the game set an
    /// <c>ENetMultiplayerPeer</c>. In new code, send commands and packets. Set one once on every machine, before a match or
    /// in one: it connects with each match this machine is in, and waits between them.
    /// <para>Each machine can send about 20 KB a second, to all players together: a chat, a lobby or a small game. What moves
    /// all the time belongs in the match. A <c>MultiplayerSynchronizer</c> sends every frame until you set its
    /// <c>ReplicationInterval</c>.</para>
    /// <code>public override void _Ready() => Multiplayer.MultiplayerPeer = CheetahMultiplayerPeer.Create();</code>
    /// Godot's server, peer 1, is the first player there who has set one, and every other peer's ID is their player number.
    /// When that player leaves, <c>Multiplayer.ServerDisconnected</c> is raised and the lowest number left becomes peer 1.
    /// Simulated code can't use it: write a <c>[Command]</c> there.
    /// </summary>
    public static class CheetahMultiplayerPeer
    {
        /// <summary>Makes a peer to give <c>Multiplayer.MultiplayerPeer</c>.</summary>
        public static MultiplayerPeer Create() =>
            GD.Load<Script>("res://addons/purr/runtime/cheetah_multiplayer_peer.gd").Call("new").AsGodotObject() as MultiplayerPeer;

        /// <summary>The player whose peer ID is <paramref name="id"/>. <c>default</c> if there is none.</summary>
        public static PlayerID GetPlayer(MultiplayerPeer peer, int id) => new PlayerID(peer.Call("get_player", id).AsUInt32());

        /// <summary>The peer ID of a player, for <c>RpcId</c>. 0 if nobody is connected yet.</summary>
        public static int GetPeerId(MultiplayerPeer peer, PlayerID player) => peer.Call("get_peer_id", (long)player.Id).AsInt32();
    }
}
