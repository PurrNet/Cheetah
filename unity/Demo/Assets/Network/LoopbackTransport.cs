// The arena's matches on PurrNet's UDP Transport, on 127.0.0.1 and nothing else. UDPTransport.Listen binds its port
// on every interface of the machine, and its client's socket the same way, and it has no setting for either;
// the owner has given this demo the loopback address alone. So
// this starts the transport's two LiteNetLib managers itself, which are private, on 127.0.0.1, and walks the
// transport's states as its own Listen does: everything after that is PurrNet's code and the package's adapter's.
// It is the tests' LoopbackMatchTransport (unity/tests/transports/project) without what only the tests ask.
// Compiled only where PurrNet's package is in the project (DEMO_PURRNET, Demo.Network.asmdef).

using System;
using System.Globalization;
using System.Net;
using System.Reflection;
using LiteNetLib;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using ConnectionState = PurrNet.Transports.ConnectionState; // LiteNetLib has one of its own

public class LoopbackTransport : PurrMatchTransport
{
    const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;

    static T Field<T>(UDPTransport udp, string name)
    {
        var field = typeof(UDPTransport).GetField(name, Any);
        if (field == null) throw new MissingFieldException($"This version of PurrNet's UDPTransport has no field {name}, which LoopbackTransport needs");
        return (T)field.GetValue(udp);
    }

    static void State(UDPTransport udp, string name, ConnectionState state, bool asServer)
    {
        var property = typeof(UDPTransport).GetProperty(name, Any);
        var trigger = typeof(UDPTransport).GetMethod("TriggerConnectionStateEvent", Any);
        if (property == null || trigger == null) throw new MissingMemberException($"This version of PurrNet's UDPTransport has no {name} setter or no TriggerConnectionStateEvent, which LoopbackTransport needs");
        property.SetValue(udp, state);
        trigger.Invoke(udp, new object[] { asServer });
    }

    protected override void Listen(GenericTransport t, ushort port)
    {
        if (!(t is UDPTransport udp))
        {
            base.Listen(t, port);
            return;
        }
        var server = Field<NetManager>(udp, "_server");
        var threaded = Field<bool>(udp, "_threadedSockets");
        server.IPv6Enabled = false;
        State(udp, "listenerState", ConnectionState.Connecting, true);
        var started = threaded ? server.Start(IPAddress.Loopback, IPAddress.IPv6Loopback, port)
                               : server.StartInManualMode(IPAddress.Loopback, IPAddress.IPv6Loopback, port);
        if (started)
        {
            State(udp, "listenerState", ConnectionState.Connected, true);
        }
        else
        {
            State(udp, "listenerState", ConnectionState.Disconnecting, true);
            State(udp, "listenerState", ConnectionState.Disconnected, true);
        }
    }

    protected override void Connect(GenericTransport t, string text)
    {
        if (t is UDPTransport udp)
        {
            var client = Field<NetManager>(udp, "_client");
            var threaded = Field<bool>(udp, "_threadedSockets");
            client.IPv6Enabled = false;
            // Bound before UDPTransport.Connect would bind it to every interface: a manager that runs isn't started
            // again, so the transport's own Start(0) is nothing and its Connect goes on
            if (!client.IsRunning)
            {
                client.ManualLogic = threaded;
                var started = threaded ? client.Start(IPAddress.Loopback, IPAddress.IPv6Loopback, 0)
                                       : client.StartInManualMode(IPAddress.Loopback, IPAddress.IPv6Loopback, 0);
                if (!started) throw new InvalidOperationException("LiteNetLib couldn't bind a socket on 127.0.0.1 for the client");
            }
        }
        base.Connect(t, text);
    }

    // The room others join by: this machine's loopback address and the port
    protected override string Address(GenericTransport t, ushort port)
    {
        if (!(t is UDPTransport)) return base.Address(t, port);
        return "127.0.0.1:" + port.ToString(CultureInfo.InvariantCulture);
    }

    // Where the transport's sockets are bound, for the tests to check that nothing listens anywhere else: "" for one
    // that isn't running
    public static string Bound(UDPTransport udp, bool server)
    {
        var manager = Field<NetManager>(udp, server ? "_server" : "_client");
        if (manager == null || !manager.IsRunning) return "";
        var socket = typeof(LiteNetManager).GetField("_udpSocketv4", Any)?.GetValue(manager) as System.Net.Sockets.Socket;
        var six = typeof(LiteNetManager).GetField("_udpSocketv6", Any)?.GetValue(manager) as System.Net.Sockets.Socket;
        if (socket == null) return "?";
        return socket.LocalEndPoint + (six != null ? " and " + six.LocalEndPoint : "");
    }
}
