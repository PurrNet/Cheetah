// A carrier of the tests' own under the adapter: PurrNet's ITransport over TCP on the loopback address, with one
// channel, reliable and ordered, as PurrNet's WebSocket, Local and Nakama transports have. It shows two things the
// UDP Transport can't: that the adapter carries a match on a transport it knows nothing of (only what GenericTransport
// and ITransport say), and that a match plays on a carrier with no unreliable channel. PurrNet's own reliable-only
// transports aren't run here: its WebSocket server listens on every interface, and its Local Transport joins two
// ends in one process, where there is one game.
//
// Messages are [u16 length][bytes] on the stream. It listens on 127.0.0.1 and nowhere else.

using System;
using System.Collections.Generic;
using System.Net;
using System.Net.Sockets;
using PurrNet.Transports;
using UnityEngine;

namespace MatchTransportTests
{
    public class TcpCarrier : GenericTransport, ITransport
    {
        sealed class Peer
        {
            public Socket socket;
            public Connection connection;
            public readonly byte[] held = new byte[1 << 17];
            public int size;
        }

        public event OnConnected onConnected;
        public event OnDisconnected onDisconnected;
        public event OnDataReceived onDataReceived;
        public event OnDataSent onDataSent;
        public event OnConnectionState onConnectionState;

        public ConnectionState listenerState { get; private set; } = ConnectionState.Disconnected;
        public ConnectionState clientState { get; private set; } = ConnectionState.Disconnected;

        readonly List<Connection> all = new List<Connection>();
        readonly List<Peer> peers = new List<Peer>();
        readonly byte[] frame = new byte[2 + 65535];
        Socket listener;
        Peer server;
        bool refused;
        int next = 1;

        public IReadOnlyList<Connection> connections => all;
        public override bool isSupported => true;
        public override ITransport transport => this;

        // Where it listens, for the tests to check: "" when it doesn't
        public string Listening => listener != null ? listener.LocalEndPoint.ToString() : "";

        protected override void StartClientInternal()
        {
        }

        protected override void StartServerInternal()
        {
        }

        public bool SupportsChannel(Channel channel) => channel == Channel.ReliableOrdered;

        // A stream: a message of any length a frame of this goes whole
        public int GetMTU(Connection target, Channel channel, bool asServer) => 60000;

        public void RaiseDataReceived(Connection conn, ByteData data, bool asServer) => onDataReceived?.Invoke(conn, data, asServer);

        public void RaiseDataSent(Connection conn, ByteData data, bool asServer) => onDataSent?.Invoke(conn, data, asServer);

        void Listener(ConnectionState state)
        {
            if (listenerState == state) return;
            listenerState = state;
            onConnectionState?.Invoke(state, true);
        }

        void Client(ConnectionState state)
        {
            if (clientState == state) return;
            clientState = state;
            onConnectionState?.Invoke(state, false);
        }

        public void Listen(ushort port)
        {
            if (listenerState != ConnectionState.Disconnected) return;
            Listener(ConnectionState.Connecting);
            try
            {
                listener = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
                listener.ExclusiveAddressUse = true;
                listener.Bind(new IPEndPoint(IPAddress.Loopback, port));
                listener.Listen(16);
                Listener(ConnectionState.Connected);
            }
            catch (SocketException)
            {
                listener?.Close();
                listener = null;
                Listener(ConnectionState.Disconnecting);
                Listener(ConnectionState.Disconnected);
            }
        }

        public void StopListening()
        {
            if (listenerState == ConnectionState.Disconnected) return;
            Listener(ConnectionState.Disconnecting);
            foreach (var peer in peers) Close(peer.socket);
            peers.Clear();
            all.Clear();
            listener?.Close();
            listener = null;
            next = 1;
            Listener(ConnectionState.Disconnected);
        }

        public void Connect(string ip, ushort port)
        {
            if (clientState != ConnectionState.Disconnected) return;
            Client(ConnectionState.Connecting);
            var socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp) { NoDelay = true };
            try
            {
                // On the loopback address this answers at once, one way or the other
                socket.Connect(new IPEndPoint(IPAddress.Parse(ip), port));
                server = new Peer { socket = socket, connection = new Connection(0) };
            }
            catch (Exception e) when (e is SocketException || e is FormatException)
            {
                socket.Close();
                refused = true; // Said as the next messages are received, as a transport says it
            }
        }

        public void Disconnect()
        {
            if (clientState == ConnectionState.Disconnected) return;
            Client(ConnectionState.Disconnecting);
            if (server != null) Close(server.socket);
            server = null;
            refused = false;
            Client(ConnectionState.Disconnected);
        }

        static void Close(Socket socket)
        {
            try
            {
                socket.Shutdown(SocketShutdown.Both);
            }
            catch (SocketException)
            {
                // Closed by the other end already
            }
            socket.Close();
        }

        public void CloseConnection(Connection conn)
        {
            for (var i = 0; i < peers.Count; i++)
            {
                if (peers[i].connection != conn) continue;
                Close(peers[i].socket);
                peers.RemoveAt(i);
                all.Remove(conn);
                onDisconnected?.Invoke(conn, DisconnectReason.ServerRequest, true);
                return;
            }
        }

        public void SendToClient(Connection target, ByteData data, Channel method = Channel.ReliableOrdered)
        {
            if (listenerState != ConnectionState.Connected) return;
            foreach (var peer in peers)
            {
                if (peer.connection != target) continue;
                Send(peer.socket, data);
                RaiseDataSent(target, data, true);
                return;
            }
        }

        public void SendToServer(ByteData data, Channel method = Channel.ReliableOrdered)
        {
            if (clientState != ConnectionState.Connected || server == null) return;
            Send(server.socket, data);
            RaiseDataSent(default, data, false);
        }

        void Send(Socket socket, ByteData data)
        {
            if (data.length > 65535) throw new ArgumentException($"a message of {data.length} bytes is longer than this carrier frames (65535)");
            frame[0] = (byte)data.length;
            frame[1] = (byte)(data.length >> 8);
            Buffer.BlockCopy(data.data, data.offset, frame, 2, data.length);
            try
            {
                socket.Send(frame, 0, 2 + data.length, SocketFlags.None);
            }
            catch (SocketException)
            {
                // The other end went: its close is read as the next messages are received
            }
        }

        public void SendMessages(float delta)
        {
        }

        public void ReceiveMessages(float delta)
        {
            while (listener != null && listener.Poll(0, SelectMode.SelectRead))
            {
                var socket = listener.Accept();
                socket.NoDelay = true;
                var peer = new Peer { socket = socket, connection = new Connection(next++) };
                peers.Add(peer);
                all.Add(peer.connection);
                onConnected?.Invoke(peer.connection, true);
            }
            for (var i = peers.Count - 1; i >= 0; i--)
            {
                var peer = peers[i];
                if (Read(peer, true)) continue;
                Close(peer.socket);
                peers.RemoveAt(i);
                all.Remove(peer.connection);
                onDisconnected?.Invoke(peer.connection, DisconnectReason.ClientRequest, true);
            }
            if (refused)
            {
                refused = false;
                Client(ConnectionState.Disconnected);
                onDisconnected?.Invoke(default, DisconnectReason.ConnectionFailed, false);
            }
            if (server != null && clientState == ConnectionState.Connecting)
            {
                Client(ConnectionState.Connected);
                onConnected?.Invoke(server.connection, false);
            }
            if (server != null && clientState == ConnectionState.Connected && !Read(server, false))
            {
                Close(server.socket);
                server = null;
                Client(ConnectionState.Disconnected);
                onDisconnected?.Invoke(default, DisconnectReason.ServerRequest, false);
            }
        }

        // What arrived from `peer`, a message at a time: false once its end of the stream closed
        bool Read(Peer peer, bool asServer)
        {
            try
            {
                while (peer.socket.Poll(0, SelectMode.SelectRead))
                {
                    var got = peer.socket.Receive(peer.held, peer.size, peer.held.Length - peer.size, SocketFlags.None);
                    if (got <= 0) return false;
                    peer.size += got;
                    var at = 0;
                    while (peer.size - at >= 2)
                    {
                        var length = peer.held[at] | peer.held[at + 1] << 8;
                        if (peer.size - at - 2 < length) break;
                        onDataReceived?.Invoke(peer.connection, new ByteData(peer.held, at + 2, length), asServer);
                        at += 2 + length;
                    }
                    if (at > 0)
                    {
                        Buffer.BlockCopy(peer.held, at, peer.held, 0, peer.size - at);
                        peer.size -= at;
                    }
                }
                return true;
            }
            catch (SocketException)
            {
                return false;
            }
        }

        void OnDisable()
        {
            StopListening();
            Disconnect();
        }
    }
}
