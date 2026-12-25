// The Match Transport as the tests run it: on PurrNet's UDP Transport with its sockets bound to the loopback address
// and nothing else. UDPTransport.Listen(port) binds the port on every interface of the machine and its client's
// socket is bound the same way, and it has no setting for either,
// so this starts the transport's two LiteNetLib managers itself, which are private, and walks the
// transport's states as its own Listen does. Everything after that is the transport's own code and the adapter's.

using System;
using System.Globalization;
using System.Net;
using System.Reflection;
using LiteNetLib;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using ConnectionState = PurrNet.Transports.ConnectionState; // LiteNetLib has one of its own

namespace MatchTransportTests
{
    public class LoopbackMatchTransport : PurrMatchTransport
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;

        // How many times each was asked, for the tests
        public int Listens { get; private set; }
        public int Connects { get; private set; }

        static T Field<T>(UDPTransport udp, string name)
        {
            var field = typeof(UDPTransport).GetField(name, Any);
            if (field == null) throw new MissingFieldException($"PurrNet's UDPTransport has no field {name} in this version: LoopbackMatchTransport binds its sockets through it");
            return (T)field.GetValue(udp);
        }

        static void State(UDPTransport udp, string name, ConnectionState state, bool asServer)
        {
            var property = typeof(UDPTransport).GetProperty(name, Any);
            var trigger = typeof(UDPTransport).GetMethod("TriggerConnectionStateEvent", Any);
            if (property == null || trigger == null) throw new MissingMemberException($"PurrNet's UDPTransport has no {name} to set, or no TriggerConnectionStateEvent, in this version");
            property.SetValue(udp, state);
            trigger.Invoke(udp, new object[] { asServer });
        }

        protected override void Listen(GenericTransport t, ushort port)
        {
            Listens++;
            if (!(t is UDPTransport udp))
            {
                base.Listen(t, port); // The tests' own carrier, which listens on the loopback address by itself
                return;
            }
            var server = Field<NetManager>(udp, "_server");
            var threaded = Field<bool>(udp, "_threadedSockets");
            server.IPv6Enabled = false;
            // As UDPTransport.Listen, on one address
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
            Connects++;
            if (!(t is UDPTransport udp))
            {
                base.Connect(t, text);
                return;
            }
            var client = Field<NetManager>(udp, "_client");
            var threaded = Field<bool>(udp, "_threadedSockets");
            client.IPv6Enabled = false;
            // The client's socket, bound before UDPTransport.Connect would bind it to every interface: a manager
            // that runs isn't started again, so the transport's own Start(0) is nothing and its Connect goes on
            if (!client.IsRunning)
            {
                client.ManualLogic = threaded;
                var started = threaded ? client.Start(IPAddress.Loopback, IPAddress.IPv6Loopback, 0)
                                       : client.StartInManualMode(IPAddress.Loopback, IPAddress.IPv6Loopback, 0);
                if (!started) throw new InvalidOperationException("LiteNetLib couldn't bind a socket on 127.0.0.1 for the client");
            }
            base.Connect(t, text);
        }

        protected override string Address(GenericTransport t, ushort port)
        {
            if (t is PurrTransport) return base.Address(t, port); // A room's name, which is no address of this machine
            return "127.0.0.1:" + port.ToString(CultureInfo.InvariantCulture);
        }

        // The plain adapter's own ways with addresses, which no test here reaches by opening a match on it (it would
        // listen on every interface): what Session.Join's text splits into, and this machine's address on its
        // network, which with the port is what a host on PurrNet's UDP says in Session.room
        public static (string host, ushort port) SplitOf(string text, ushort fallback)
        {
            Split(text, fallback, out var host, out var port);
            return (host, port);
        }

        public static string Local => LocalAddress();

        // The address the transport's two sockets are bound to, for the tests to check that nothing of theirs
        // listens anywhere else: "" for one that isn't running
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
}
