extern alias server;

// PurrLay's own UDP port and TLS, saying every message of a Consensus player back: what platform/src/relay_udp.c is
// checked against (README.md). It prints its port and its certificate's SHA-256, and ends with its input.
using System.Collections.Concurrent;
using System.Net;
using System.Net.Sockets;
using System.Net.WebSockets;
#if PurrRelay
using UdpServer = server::PurrRelay.UdpServerV2;
#else
using UdpServer = server::PurrLay.UdpServerV2;
#endif

if (Environment.GetEnvironmentVariable("PURR_HIDDEN") != "1" ||
    !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("FLY_APP_NAME")))
    throw new InvalidOperationException("Run the hidden loopback test outside Fly.");
Environment.SetEnvironmentVariable("RELAY_LISTEN_LOOPBACK", "true");
using var identity = new ConsensusUdpIdentity();
int port;
using (var probe = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0)))
    port = ((IPEndPoint)probe.Client.LocalEndPoint!).Port;

var players = new ConcurrentDictionary<int, ConsensusUdp>();
int last = 0;
UdpServer? relay = null;
using var listening = relay = new UdpServer(port, new UdpServerCallbacks
{
    ReserveConnId = _ => Interlocked.Increment(ref last),
    OnClientLeft = player => { if (players.TryRemove(player.connId, out var session)) session.Dispose(); },
    OnDataReceived = (_, _) => throw new InvalidOperationException(),
    OnFramedData = (player, data, ordered) =>
    {
        int id = player.connId;
        var bytes = data.AsSpan();
        if (!ordered) throw new InvalidDataException();
        if (!players.TryGetValue(id, out var session))
        {
            if (bytes.Length < 3 || bytes[0] != 0xc3 || bytes[1] != 3) throw new InvalidDataException();
            bytes = bytes[2..];
            session = players[id] = new ConsensusUdp(identity, sealedBytes =>
            {
                if (!relay!.TrySendOrdered(id, sealedBytes.AsSpan())) throw new IOException();
            }, () => relay!.KickClient(id));
            _ = Echo(session);
        }
        if (!session.Input(bytes)) throw new IOException();
    },
});
Console.WriteLine(port + " " + identity.Pin);
await Console.In.ReadToEndAsync();

static async Task Echo(ConsensusUdp session)
{
    try
    {
        using var player = await Task.Run(() => session.AcceptAsync(CancellationToken.None));
        var message = new byte[6144];
        while (true)
        {
            var got = await player.ReceiveAsync(new ArraySegment<byte>(message), CancellationToken.None);
            if (got.MessageType == WebSocketMessageType.Close) break;
            await player.SendAsync(new ArraySegment<byte>(message, 0, got.Count), WebSocketMessageType.Binary, true, CancellationToken.None);
        }
        await player.CloseOutputAsync(WebSocketCloseStatus.NormalClosure, "", CancellationToken.None);
    }
    catch (Exception e) when (e is IOException or WebSocketException or OperationCanceledException or ObjectDisposedException
        or System.Security.Authentication.AuthenticationException) { }
}
