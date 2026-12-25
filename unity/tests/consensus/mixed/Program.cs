// The same framed pipe as PurrLay.Stress/WebRtcPeer. Loopback only.
using System.Buffers.Binary;
using System.Net.Security;
using System.Net.WebSockets;
using System.Security.Authentication;
using System.Security.Cryptography;
using System.Threading.Channels;
using LiteNetLib;

using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(60));
var input = Console.OpenStandardInput();
var output = Console.OpenStandardOutput();
var header = new byte[9];
async Task<byte[]> Receive()
{
    await input.ReadExactlyAsync(header, limit.Token);
    int n = BinaryPrimitives.ReadInt32LittleEndian(header.AsSpan(5));
    if (header[1] != 1 || n < 1 || n > 6145) throw new InvalidDataException();
    var packet = new byte[n];
    await input.ReadExactlyAsync(packet, limit.Token);
    return packet;
}

var pin = await Receive();
if (header[0] == 1 && pin.AsSpan().SequenceEqual("legacy"u8))
{
    await PlayerHosted();
    return;
}
if (header[0] != 1 || pin.Length != 64) throw new InvalidDataException();
using var ws = await Connect(int.Parse(args[0]), System.Text.Encoding.ASCII.GetString(pin));
await output.WriteAsync(new byte[] { 1, 1, 0, 0, 0, 0, 0, 0, 0 });
async Task Read()
{
    var frame = new byte[6154];
    frame[0] = 2;
    frame[1] = 1;
    frame[9] = 2;
    while (true)
    {
        var result = await ws.ReceiveAsync(new ArraySegment<byte>(frame, 10, 6144), limit.Token);
        if (!result.EndOfMessage || result.MessageType != WebSocketMessageType.Binary) return;
        BinaryPrimitives.WriteInt32LittleEndian(frame.AsSpan(5), result.Count + 1);
        await output.WriteAsync(frame.AsMemory(0, 10 + result.Count), limit.Token);
    }
}
async Task Write()
{
    while (true)
    {
        var body = await Receive();
        if (header[0] == 3) return;
        if (header[0] != 2 || body[0] != 2) throw new InvalidDataException();
        await ws.SendAsync(new ArraySegment<byte>(body, 1, body.Length - 1), WebSocketMessageType.Binary, true, limit.Token);
    }
}
await await Task.WhenAny(Read(), Write());

// A Consensus player over UDP, of PurrLay's own stream and .NET's TLS: the players' own is C's (platform/src/relay_udp.c)
async Task<WebSocket> Connect(int port, string pin)
{
    var events = new EventBasedLiteNetListener();
    var manager = new LiteNetManager(events) { UnsyncedEvents = true, AutoRecycle = true, IPv6Enabled = false, UpdateTime = 5, ReliableRepairs = true };
    var connected = new TaskCompletionSource<LiteNetPeer>(TaskCreationOptions.RunContinuationsAsynchronously);
    LiteNetPeer relay = null;
    byte[] marker = [0xc3, 3];
    var wire = new ConsensusUdpStream(data =>
    {
        relay.Send([.. marker, .. data], DeliveryMethod.ReliableOrdered);
        marker = [];
        manager.TriggerUpdate();
    }, () => ThreadPool.QueueUserWorkItem(_ => manager.Stop()));
    events.PeerConnectedEvent += peer => connected.TrySetResult(peer);
    events.PeerDisconnectedEvent += (_, _) => { connected.TrySetException(new IOException("The relay disconnected.")); wire.Dispose(); };
    events.NetworkReceiveEvent += (_, packet, _) => { if (!wire.Input(packet.GetRemainingBytesSegment())) wire.Dispose(); };
    if (!manager.Start() || manager.Connect("127.0.0.1", port, "PurrNet") == null) throw new IOException("Unable to start UDP.");
    relay = await connected.Task.WaitAsync(limit.Token);
    var tls = new SslStream(wire, false, (_, cert, _, _) => cert != null &&
        Convert.ToHexString(SHA256.HashData(cert.GetRawCertData())).Equals(pin, StringComparison.OrdinalIgnoreCase));
    await tls.AuthenticateAsClientAsync("purrlay-udp", null, SslProtocols.Tls12 | SslProtocols.Tls13, false).WaitAsync(limit.Token);
    return new ConsensusUdpSocket(wire, tls);
}

// Unmodified Player Hosted framing on the same UDP V2 socket.
async Task PlayerHosted()
{
    var events = new EventBasedLiteNetListener();
    var manager = new LiteNetManager(events) { UnsyncedEvents = true, AutoRecycle = true, IPv6Enabled = false };
    var connected = new TaskCompletionSource<LiteNetPeer>(TaskCreationOptions.RunContinuationsAsynchronously);
    var messages = Channel.CreateBounded<byte[]>(16);
    events.PeerConnectedEvent += peer => connected.TrySetResult(peer);
    events.PeerDisconnectedEvent += (_, _) => messages.Writer.TryComplete(new IOException());
    events.NetworkReceiveEvent += (_, packet, method) =>
    {
        var data = packet.GetRemainingBytesSegment();
        var frame = new byte[10 + data.Count];
        frame[0] = 2;
        frame[1] = 1;
        frame[9] = (byte)method;
        BinaryPrimitives.WriteInt32LittleEndian(frame.AsSpan(5), 1 + data.Count);
        data.AsSpan().CopyTo(frame.AsSpan(10));
        if (!messages.Writer.TryWrite(frame)) messages.Writer.TryComplete(new IOException());
    };
    try
    {
        if (!manager.Start() || manager.Connect("127.0.0.1", int.Parse(args[0]), "PurrNet") == null)
            throw new IOException("Unable to start player-hosted UDP.");
        var remote = await connected.Task.WaitAsync(limit.Token);
        await output.WriteAsync(new byte[] { 1, 1, 0, 0, 0, 0, 0, 0, 0 });
        async Task Incoming()
        {
            await foreach (var frame in messages.Reader.ReadAllAsync(limit.Token))
                await output.WriteAsync(frame, limit.Token);
        }
        async Task Outgoing()
        {
            while (true)
            {
                var body = await Receive();
                if (header[0] == 3) return;
                if (header[0] != 2 || body[0] != 2) throw new InvalidDataException();
                remote.Send(body, 1, body.Length - 1, DeliveryMethod.ReliableOrdered);
            }
        }
        await await Task.WhenAny(Incoming(), Outgoing());
    }
    finally { manager.Stop(); }
}
