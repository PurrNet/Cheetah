using System;
using System.Collections.Generic;
using System.Globalization;
using PurrNet.Transports;
using UnityEngine;
#if PURR_UNITY_WEB_REQUEST
using UnityEngine.Networking;
#endif

namespace PurrNet.Cheetah.Unity
{
    /// <summary>
    /// Runs matches on a PurrNet transport, without a <c>NetworkManager</c>. <c>Session.Open()</c> listens on it and
    /// <c>Session.Join(text)</c> connects through it. <para> It is added next to a PurrNet transport (like UDP
    /// Transport) when you press Play. Add it yourself to choose a transport on another object, or if the scene has
    /// several. </para>
    /// </summary>
    [AddComponentMenu("PurrNet Cheetah/Match Transport")]
    [DisallowMultipleComponent]
    public unsafe class PurrMatchTransport : MonoBehaviour, IPurrNetworkSaysLost, IPurrNetworkFlushes, IPurrNetworkJoins, IPurrNetworkTakesCodes
    {
        [Tooltip("The PurrNet transport that carries the game's matches. Leave empty to use the one on this GameObject.")]
        public GenericTransport transport;

        [Tooltip("Largest unreliable message the transport can send in one piece, in bytes. 0 uses the transport's own limit. Matches need at least 800.")]
        [Min(0)]
        public int datagram;

        // Datagrams sent and received since the component was made, with their bytes, and those dropped here (longer
        // than a session takes, or more in a frame than a batch holds): for a test, a graph or a bug report
        public long Sent { get; private set; }
        public long Received { get; private set; }
        public long SentBytes { get; private set; }
        public long ReceivedBytes { get; private set; }
        public long Dropped { get; private set; }

        // What the match asked of the transport last, and whether it has it: listening, or connected to the host
        public PurrNetworkAsk Doing => doing;
        public bool Up => up;

        // Hosting a game whose matches change hands: one of its players is named to take the match over
        public bool Named => named;
        // The match it carries changed hands: its host went, and it goes on here or on the machine this one joined
        public bool Moved => moved;

        const int Longest = 1200;             // PURR_NET_MTU: no session takes a longer datagram
        const int Most = 8 * 1024 * 1024;     // A frame's batch at the most, as the embed's own
        const ushort DefaultPort = 7777;      // Purr's own (PURR_DEFAULT_PORT), for a transport that has ports but no port of its own

        struct End
        {
            public uint serial, peer;
            public bool match;                // The match ends here, for `reason`; else the player at `peer` is gone
            public PurrDisconnect reason;
            public string message;
        }

        GenericTransport heard;               // The transport whose events this is subscribed to...
        ITransport net;                       // ...and its interface
        PurrRunner runner;
        PurrNetworkAsk doing;                 // What the transport was started for
        uint acted;                           // ...and the number the match gave that asking
        ushort port;                          // Hosting: the port...
        string code = "";                     // ...and the code Session.Open gave the match, "" for none
        string joined = "";                   // Joining: what Session.Join was given
        PurrTransport borrowed;               // Purr Transport, where a match's room is in the place of its own Room Name...
        string borrowedAs, ownRoom;           // ...by this name, and the one it had
#if PURR_PURRNET_DISCOVERY
        bool ownDiscovery;
#endif
        Channel channel = Channel.Unreliable;
        bool up;                              // It listens, or the connection to the host is made...
        bool said;                            // ...and the match was told
        bool down;                            // The transport stopped with no reason given
        bool threw;                           // A send threw, which the Console was told once
        bool moved;                           // The asking is of a match that changed hands: its host went
        bool migrates;                        // The game's matches change hands: hosting, this names who takes one over...
        bool routes;                          // ...where the transport says how a player's machine is reached
        bool named;                           // ...and it has: the player at `successor`
        uint successor;
        float nameAt;                         // When to ask again, where nobody could be named
        float again;                          // A moved match's host wasn't there yet: when to try once more, 0 for never
        System.Threading.Tasks.Task<MigrationJoinInfo> claim; // A moved match's room, asked of its relay
        float claimAt;                        // ...and when to ask again where the relay said not yet, 0 for never
        byte[] incoming = new byte[16 * 1024]; // What arrived since the last frame, as purr/embed.h's records
        int incomingSize;
        byte[] outgoing = new byte[16 * 1024]; // The match's batch, where the transport can read it
        readonly List<End> ended = new List<End>(4);

        // The transport this carries on: the one named, else the one beside it
        public GenericTransport Transport
        {
            get
            {
                if (transport != null) return transport;
                TryGetComponent(out GenericTransport beside);
                return beside;
            }
        }

        public int Datagram
        {
            get
            {
                if (datagram > 0) return datagram;
                var t = Transport;
                return t != null ? Carries(t) : 0;
            }
        }

        // The largest datagram every connection of `t` carries unreliably, from its first moment: 0 for 1,200 or more.
        protected virtual int Carries(GenericTransport t)
        {
            int says = Carried(t, false);
            return says >= Longest ? 0 : says;
        }

        // The most `t` says it carries, 0 where it doesn't: PurrManagerNetwork's to ask too, of a manager's transport.
        // `server`: whether players join this machine
        internal static int Carried(GenericTransport t, bool server)
        {
            // A Composite Transport carries a client's match on the one line it picked. A server's lines may differ:
            // it says the most, and each player's session goes by what that player's own line carries
            // (purr/session.h: the shorter of the two ends)
            if (t is CompositeTransport several)
            {
                if (server) return 0;
                t = several.clientTransport;
            }
            if (t == null) return 0;
            // LiteNetLib starts every connection at 1,024 bytes with one of its own in front, and finding the path's
            // size only raises that. (UDPTransport.GetMTU says 1,024 with no connection: one more than a send takes.)
            if (t is UDPTransport) return 1023;
            // The relay keeps 16 bytes of each of those for itself; its WebRTC channels take 1,024
            if (t is PurrTransport) return 1007;
            int says;
            try
            {
                says = t.transport.GetMTU(default, Pick(t.transport), true);
            }
            catch (Exception)
            {
                says = 0;
            }
            return says <= 0 ? 0 : says;
        }

        // Datagrams go unreliably where the transport has that; where it has only reliable channels (a WebSocket,
        // PurrNet's Local Transport) they go on one of those, and a lost packet then holds back the ones behind it.
        internal static Channel Pick(ITransport t)
        {
            if (t.SupportsChannel(Channel.Unreliable)) return Channel.Unreliable;
            if (t.SupportsChannel(Channel.ReliableUnordered)) return Channel.ReliableUnordered;
            return Channel.ReliableOrdered;
        }

        // Whether all `t` sends arrives in order, whatever it's sent as: it has no other way (a WebSocket, PurrNet's
        // Local Transport). `server`: whether players join this machine, on the lines of a Composite Transport they
        // chose, which may differ
        internal static bool Reliable(GenericTransport t, bool server)
        {
            if (t is CompositeTransport several) t = server ? null : several.clientTransport;
            return t != null && Pick(t.transport) == Channel.ReliableOrdered;
        }

        void OnEnable()
        {
            Hear(Transport);
            // Enabled, or added, while a game runs that has no network: its matches go on this from now on
            var running = PurrRunner.current;
            if (running != null && running.network == null) running.network = this;
        }

        void OnDisable()
        {
            // A match that is on the transport ends here, saying why: nothing would carry it
            if (doing != PurrNetworkAsk.Idle && runner != null && runner.running)
            {
                runner.NetworkFailed(acted, PurrDisconnect.Failed,
                    "The match's transport was disabled or destroyed. Keep the Match Transport and its transport on a GameObject that lasts as long as the match, like the runner's.");
                Flush(runner, Time.unscaledDeltaTime);
            }
            Halt();
            GiveBack();
            Hear(null);
            if (runner != null && ReferenceEquals(runner.network, this)) runner.network = null;
            runner = null;
        }

        void Hear(GenericTransport from)
        {
            if (ReferenceEquals(heard, from)) return;
            if (net != null)
            {
                net.onDataReceived -= OnData;
                net.onConnected -= OnConnected;
                net.onDisconnected -= OnDisconnected;
                net.onConnectionState -= OnState;
            }
            heard = from;
            net = from != null ? from.transport : null;
            if (net == null) return;
            net.onDataReceived += OnData;
            net.onConnected += OnConnected;
            net.onDisconnected += OnDisconnected;
            net.onConnectionState += OnState;
            channel = Pick(net);
        }

        // ---- Each frame ----

        public void BeforeFrame(PurrRunner from)
        {
            runner = from;
            if (net == null || doing == PurrNetworkAsk.Idle) return;
            if (moved) Move();
            Asked();
            float delta = Time.unscaledDeltaTime;
            try
            {
                // As PurrNet pumps a transport that has no manager (GenericTransport.Ping)
                net.UnityUpdate(delta);
                net.ReceiveMessages(delta);
            }
            catch (Exception e)
            {
                Debug.LogException(e, this);
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = $"The transport ({heard.GetType().Name}) threw an exception while receiving: {e.Message}" });
            }
            if (up && !said) Say(from);
            if (incomingSize > 0)
            {
                from.NetworkIn(acted, incoming, incomingSize);
                incomingSize = 0;
            }
        }

        public void AfterFrame(PurrRunner from)
        {
            runner = from;
            // Which connections ended, said after the frame that read what arrived before they did: a goodbye that
            // came with its connection's end is the reason the game hears
            if (down)
            {
                down = false;
                if (!Waits() && !AsksWhy()) ended.Add(Stopped());
            }
            for (var i = 0; i < ended.Count; i++)
            {
                var end = ended[i];
                if (end.match) from.NetworkFailed(end.serial, end.reason, end.message);
                else from.NetworkPeer(end.serial, end.peer, false);
            }
            ended.Clear();
            Flush(from, Time.unscaledDeltaTime);
            from.NetworkState(out var state);
            if (state.serial != acted) Follow(from, ref state);
            if (migrates && !named && up && doing == PurrNetworkAsk.Host) Name(from);
        }

        public void Stop(PurrRunner from)
        {
            Flush(from, Time.unscaledDeltaTime);
            Halt();
            GiveBack();
            ended.Clear();
            acted = 0;
            runner = null;
        }

        // What the match wrote goes out now, on the transport as it is
        void IPurrNetworkFlushes.Flush(PurrRunner from) => Flush(from, 0f); // This frame's time went with its own

        void Flush(PurrRunner from, float seconds)
        {
            var records = from.NetworkOut(out var size);
            if (net == null || doing == PurrNetworkAsk.Idle) return;
            try
            {
                if (records != null && size > 0) Send(records, (int)size);
                net.SendMessages(seconds);
            }
            catch (Exception e)
            {
                Threw(e);
            }
        }

        void Send(byte* records, int size)
        {
            if (size > outgoing.Length) outgoing = new byte[Math.Max(size, outgoing.Length * 2)];
            fixed (byte* to = outgoing) Buffer.MemoryCopy(records, to, outgoing.Length, size);
            var hosting = doing == PurrNetworkAsk.Host;
            for (var at = 0; at + 8 <= size;)
            {
                var peer = BitConverter.ToUInt32(outgoing, at);
                var length = (long)BitConverter.ToUInt32(outgoing, at + 4);
                if (length <= 0 || length > size - at - 8) break;
                var data = new ByteData(outgoing, at + 8, (int)length);
                if (hosting) net.SendToClient(new Connection((int)peer), data, channel);
                else net.SendToServer(data, channel);
                Sent++;
                SentBytes += length;
                at += 8 + (((int)length + 3) & ~3);
            }
        }

        void Threw(Exception e)
        {
            if (threw) return;
            threw = true;
            Debug.LogException(e, this);
            Debug.LogError($"Purr: the match's transport ({(heard != null ? heard.GetType().Name : "none")}) threw an exception while sending. This frame's match messages were lost. " +
                           "If it says a message is too big, set the Match Transport's Datagram field to the size it can send.", this);
        }

        // ---- What the match asks ----

        void Follow(PurrRunner from, ref PurrEmbedNetwork state)
        {
            Halt(); // What it had: its last datagrams went with the batch just sent
            acted = state.serial;
            var ask = (PurrNetworkAsk)state.ask;
            if (ask == PurrNetworkAsk.Idle) return;
            Hear(Transport);
            if (net == null)
            {
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = "The Match Transport has no transport. Add a PurrNet transport (like UDP Transport) next to it, or set its Transport field." });
                return;
            }
            if (!heard.isSupported)
            {
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = $"{heard.GetType().Name} doesn't run on {Application.platform}. Use a transport that does." });
                return;
            }
            moved = state.moved != 0;
            migrates = state.migrates != 0;
            string address = null;
            ushort placed = 0;
            if (moved && !Placed(state.Text, out address, out placed))
            {
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = $"The match moved to another host, but this build can't read its address ('{state.Text}'). Every player needs the same build of the game." });
                return;
            }
            code = ask == PurrNetworkAsk.Host && !moved ? state.Text : "";
            doing = ask;
            threw = false;
            try
            {
                if (ask == PurrNetworkAsk.Host)
                {
                    routes = heard is PurrTransport || (net is IHostMigrationPeerEndpointTransport says && says.supportsPeerHostMigration);
                    if (migrates && !routes)
                    {
                        Debug.LogWarning($"Purr: host migration is on, but players can't reach each other through {heard.GetType().Name}, " +
                                         "so the match ends when its host leaves. Use UDP Transport, or override Where in your own Match Transport.", this);
                    }
                    // A match that changed hands is taken where its players were told it would be
                    port = moved && placed != 0 ? placed : Port(heard, state.port);
                    if (moved && heard is PurrTransport relay)
                    {
                        Claim(relay, from); // Its room, which the relay hands over: it listens once that's through (Move)
                        return;
                    }
                    Listen(heard, port);
                    if (net.listenerState == ConnectionState.Connected) up = true;
                }
                else
                {
                    joined = !moved ? state.Text
                        : heard is PurrTransport room ? room.roomName
                        : placed != 0 ? address + ":" + placed.ToString(CultureInfo.InvariantCulture) : address;
                    Connect(heard, joined);
                    if (net.clientState == ConnectionState.Connected) up = true;
                }
            }
            catch (Exception e)
            {
                Debug.LogException(e, this);
                down = false;
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = $"The transport ({heard.GetType().Name}) threw an exception while starting: {e.Message}" });
            }
        }

        // The transport stops, and what it says of its own stopping is nobody's news
        void Halt()
        {
            var was = doing;
            doing = PurrNetworkAsk.Idle;
            up = said = down = false;
            moved = migrates = routes = named = false;
            nameAt = again = claimAt = 0;
            claim = null;
            AskNoMore();
            incomingSize = 0;
            if (net == null || was == PurrNetworkAsk.Idle) return;
            try
            {
                if (was == PurrNetworkAsk.Host)
                {
                    var all = net.connections;
                    for (var i = 0; all != null && i < all.Count; i++) net.FlushConnection(all[i], true);
                    net.StopListening();
                }
                else
                {
                    net.FlushConnection(default, false);
                    net.Disconnect();
                }
            }
            catch (Exception e)
            {
                Debug.LogException(e, this);
            }
        }

        void Say(PurrRunner from)
        {
            said = true;
            from.NetworkReliable(acted, Reliable(heard, doing == PurrNetworkAsk.Host));
            // (For a match that changed hands, a host's address is also its word that it listens: the match is
            // taken over then, and not before)
            if (doing == PurrNetworkAsk.Host)
            {
                from.NetworkAddress(acted, Address(heard, port));
                return;
            }
            if (moved) from.NetworkAddress(acted, joined); // What the match is joined by now, for Session.room
            from.NetworkPeer(acted, 0, true);
        }

        // ---- Purr Transport's rooms ----

        // Its Room Name and Local Discovery are the project's own. A match in a room of another name, joined or opened by
        // the game's code, has them for as long as it lasts, and the next one opened without a code finds them as they were.
        // A name the game sets meanwhile is its own again, the same text too: ours is a string of its own, told by reference.
        void Borrow(PurrTransport relay, string name)
        {
            if (!ReferenceEquals(borrowed, relay)) GiveBack();
            if (!Borrowed(relay))
            {
                borrowed = relay;
                ownRoom = relay.roomName;
#if PURR_PURRNET_DISCOVERY
                ownDiscovery = relay.localDiscovery;
#endif
            }
            relay.roomName = borrowedAs = name == null ? null : new string(name.ToCharArray());
        }

        bool Borrowed(PurrTransport relay) => relay != null && ReferenceEquals(borrowed, relay) && ReferenceEquals(relay.roomName, borrowedAs);

        void GiveBack()
        {
            var relay = borrowed;
            var ours = Borrowed(relay);
            borrowed = null;
            if (!ours) return; // The game's code named one since
            relay.roomName = ownRoom;
#if PURR_PURRNET_DISCOVERY
            relay.localDiscovery = ownDiscovery;
#endif
        }

#if PURR_UNITY_WEB_REQUEST
        UnityWebRequest asking; // Whether the relay has a room by the match's code

        // The transport couldn't open the room the game named, and doesn't say why: its balancer is asked whether another
        // match has that name, as the transport asks it to join one
        bool AsksWhy()
        {
            if (doing != PurrNetworkAsk.Host || up || code.Length == 0 || !(heard is PurrTransport relay)) return false;
            if (asking != null) return true;
            try
            {
                var server = relay.masterServer ?? "";
                asking = UnityWebRequest.Get((server.EndsWith("/") ? server : server + "/") + "join");
                asking.useHttpContinue = false;
                asking.timeout = 10;
                asking.SetRequestHeader("name", code);
                asking.SetRequestHeader("Cache-Control", "no-cache");
                if (relay.hasProjectKey) asking.SetRequestHeader("project_key", relay.projectKey.Trim());
                asking.SendWebRequest();
                return true;
            }
            catch (Exception e) // An address no request can be made to, which is why the room didn't open either
            {
                Debug.LogException(e, this);
                AskNoMore();
                return false;
            }
        }

        // Before a frame: what it said
        void Asked()
        {
            if (asking == null || !asking.isDone) return;
            var there = asking.result == UnityWebRequest.Result.Success;
            AskNoMore();
            ended.Add(!there ? Stopped() : new End { serial = acted, match = true, reason = PurrDisconnect.Denied,
                message = $"Another room already has the code {code}. Open with another code, or with none for the transport's own room." });
        }

        void AskNoMore()
        {
            if (asking == null) return;
            if (!asking.isDone) asking.Abort();
            asking.Dispose();
            asking = null;
        }
#else
        // Purr Transport does nothing in a project without Unity's web requests
        bool AsksWhy() => false;
        void Asked() { }
        void AskNoMore() { }
#endif

        // ---- A match that changes hands (settings { hostMigration = true; }) ----
        //
        // The host names one of its players, and where that player's machine would take the match over: every player
        // is told. When the host leaves, or its connection is lost, the match asks the one named to host there and
        // the others to join it (the state's `moved`), and goes on from the last tick each had, with nobody leaving
        // it but the host.

        // Hosting: who takes the match over. The first player in the transport's list whose machine the others can
        // reach and whom the match takes; one still being sent the world isn't yet, and is asked about again a
        // quarter of a second on. It stays the one named until its connection ends.
        void Name(PurrRunner from)
        {
            if (!routes) return;
            var now = Time.realtimeSinceStartup;
            if (now < nameAt) return;
            nameAt = now + 0.25f;
            var all = net.connections;
            for (var i = 0; all != null && i < all.Count; i++)
            {
                string where;
                try
                {
                    where = Where(heard, all[i]);
                }
                catch (Exception e)
                {
                    Debug.LogException(e, this);
                    routes = false; // Nobody is named: the match ends with its host
                    return;
                }
                if (where == null || !from.NetworkPlace(acted, (uint)all[i].connectionId, where)) continue;
                named = true;
                successor = (uint)all[i].connectionId;
                return;
            }
        }

        // What the other players reach `player`'s machine by once it hosts, as the letters and digits a match hands
        // its players (28 at the most), or null where that can't be said: a kind, then what the kind needs.
        //   "4", the port in four hex digits, an IPv4 address in eight: UDP Transport, which says the address the
        //        host sees the player at; the port is the one this host listens on, which the player's machine
        //        takes as it takes the match (the transport's own Server Port where this host has none)
        //   "n", the port, then an address that is letters and digits as it is (a Steam ID), 23 at the most
        //   "r": Purr Transport, whose room is the place: its relay hands the room to the player that claims it
        // A machine reads it back with Placed. An IPv6 address has no kind yet: such a player isn't named.
        protected virtual string Where(GenericTransport t, Connection player)
        {
            if (t is PurrTransport) return "r";
            if (!(t.transport is IHostMigrationPeerEndpointTransport says) || !says.supportsPeerHostMigration) return null;
            if (!says.TryGetPeerMigrationEndpoint(player, out var endpoint) || !endpoint.isValid) return null;
            return Place(endpoint.address, port != 0 ? port : endpoint.port);
        }

        protected static string Place(string address, ushort port) => PurrMigrationPlace.Place(address, port);

        // What Place wrote: false for anything else
        protected static bool Placed(string where, out string address, out ushort port) => PurrMigrationPlace.Placed(where, out address, out port);

        // A match that changed hands, before a frame: what waits on time. Its new host may not listen yet when a
        // player first reaches for it (each machine learns of the move in its own frame), so a connection that was
        // never made is tried again half a second on, for as long as the match waits (30 seconds, then it ends
        // with TimedOut); and a relay's room is the new host's once the relay says so.
        void Move()
        {
            var now = Time.realtimeSinceStartup;
            if (again > 0 && now >= again && doing == PurrNetworkAsk.Join && !up)
            {
                again = 0;
                try
                {
                    Connect(heard, joined);
                }
                catch (Exception e)
                {
                    Debug.LogException(e, this);
                    ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                        message = $"The transport ({heard.GetType().Name}) threw an exception while connecting to the match's new host at {joined}: {e.Message}" });
                }
            }
            if (doing != PurrNetworkAsk.Host || !(heard is PurrTransport relay)) return;
            if (claim == null)
            {
                if (claimAt > 0 && now >= claimAt) Claim(relay, runner);
                return;
            }
            if (!claim.IsCompleted) return;
            var asked = claim;
            claim = null;
            if (asked.IsFaulted || asked.IsCanceled)
            {
                var why = asked.Exception != null ? asked.Exception.GetBaseException() : null;
                if (why is RelayMigrationRejectedException refused && refused.code == "host_connected")
                {
                    claimAt = now + 1; // The relay hasn't noticed that the host went: asked again, while the match waits
                    return;
                }
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = $"The relay couldn't hand over the match's room ({relay.roomName}): {(why != null ? why.Message : "the request was cancelled")}" });
                return;
            }
            try
            {
                Listen(heard, port); // The room is this machine's: PurrTransport takes it over as it starts
                if (net.listenerState == ConnectionState.Connected) up = true;
            }
            catch (Exception e)
            {
                Debug.LogException(e, this);
                ended.Add(new End { serial = acted, match = true, reason = PurrDisconnect.Failed,
                                    message = $"The transport ({heard.GetType().Name}) threw an exception while starting: {e.Message}" });
            }
        }

        // The relay is asked for the room of a match this machine takes over, as the player it is in the match.
        // Never run against a relay: no test reaches one without the owner's word.
        void Claim(PurrTransport relay, PurrRunner from)
        {
            claimAt = 0;
            claim = relay.ClaimHostMigrationAsync(new PlayerID((ulong)from.status.player, false));
        }

        // ---- A transport's own ways: a transport that needs more than these overrides them ----

        // The port a match opens on: the game's, where its code names one (Session.Open(9000), Session.Open(7777));
        // else, as Session.Open() says it with 0, the transport's own, where it has one (UDP Transport's Server Port),
        // or Purr's 7777.
        protected virtual ushort Port(GenericTransport t, uint asked)
        {
            if (asked > 0 && asked <= ushort.MaxValue) return (ushort)asked;
            if (t is UDPTransport udp) return udp.serverPort;
            return DefaultPort;
        }

        // Whether matches on `t` are joined by a name the game may choose, as Purr Transport's rooms are. Session.Open then
        // takes a code, which Listen has as Code: the name to open the match by, and what its Address says. On any other
        // transport such an open does nothing, and says so.
        protected virtual bool TakesCodes(GenericTransport t) => t is PurrTransport;

        // The code Session.Open gave the match this machine hosts, as the game wrote it, "" for none.
        protected string Code => code;

        bool IPurrNetworkTakesCodes.TakesCodes
        {
            get
            {
                if (this == null) return false; // Destroyed
                var t = Transport;
                return t != null && TakesCodes(t);
            }
        }

        // Starts taking players, on `port` where the transport has ports.
        protected virtual void Listen(GenericTransport t, ushort port)
        {
            if (t is PurrTransport relay)
            {
                if (code.Length > 0) Borrow(relay, code);
                else if (!moved) GiveBack(); // (One that changed hands stays in the room it was in)
                if (string.IsNullOrEmpty(relay.roomName)) relay.roomName = Guid.NewGuid().ToString("N");
            }
            t.transport.Listen(port);
        }

        // Reaches the host at `text`, which is what the game's code gave Session.Join: for UDP Transport an address
        // with or without a port ("192.168.1.5:5000", "host.example", "[::1]:5000"), the transport's own port where
        // none is said; for Purr Transport its room's name.
        protected virtual void Connect(GenericTransport t, string text)
        {
            if (t is PurrTransport relay)
            {
                Borrow(relay, text);
                t.transport.Connect(null, 0);
                return;
            }
            Split(text, t is UDPTransport udp ? udp.serverPort : DefaultPort, out var host, out var to);
            t.transport.Connect(host, to);
        }

        // Where the transport's own settings say its host is, for a game that joins by itself (the runner's Start Client
        // Flags): null where they say nothing.
        protected virtual string Toward(GenericTransport t)
        {
            if (t is PurrTransport relay) return Borrowed(relay) ? ownRoom : relay.roomName;
            if (!(t is UDPTransport udp)) return null;
            var host = string.IsNullOrWhiteSpace(udp.address) ? "127.0.0.1" : udp.address.Trim();
            if (host.IndexOf(':') >= 0 && host[0] != '[') host = "[" + host + "]";
            return host + ":" + udp.serverPort.ToString(CultureInfo.InvariantCulture);
        }

        string IPurrNetworkJoins.JoinsAt => Transport != null ? Toward(Transport) : null;

        // What others give Session.Join to join the match this machine opened, which Session.room says.
        protected virtual string Address(GenericTransport t, ushort port)
        {
            if (t is PurrTransport relay) return relay.roomName;
            return LocalAddress() + ":" + port.ToString(CultureInfo.InvariantCulture);
        }

        // "host", "host:port", "[v6]:port" and a bare IPv6 address, which has more colons than one
        protected static void Split(string text, ushort fallback, out string host, out ushort port)
        {
            host = (text ?? "").Trim();
            port = fallback;
            if (host.Length == 0) return;
            if (host[0] == '[')
            {
                var close = host.IndexOf(']');
                if (close < 0) return;
                var rest = host.Substring(close + 1);
                host = host.Substring(1, close - 1);
                if (rest.Length > 1 && rest[0] == ':' && ushort.TryParse(rest.Substring(1), NumberStyles.None, CultureInfo.InvariantCulture, out var six)) port = six;
                return;
            }
            var colon = host.IndexOf(':');
            if (colon < 0 || colon != host.LastIndexOf(':')) return;
            if (ushort.TryParse(host.Substring(colon + 1), NumberStyles.None, CultureInfo.InvariantCulture, out var said)) port = said;
            host = host.Substring(0, colon);
        }

        // This machine's address on its local network, as others there reach it: the first IPv4 address of an
        // interface that is up and has a gateway, else of any that is up. The address it has on the internet is
        // nothing a machine knows of itself: a host behind a router gives that out by hand, with the port forwarded.
        protected static string LocalAddress()
        {
            try
            {
                string any = null;
                foreach (var nic in System.Net.NetworkInformation.NetworkInterface.GetAllNetworkInterfaces())
                {
                    if (nic.OperationalStatus != System.Net.NetworkInformation.OperationalStatus.Up
                        || nic.NetworkInterfaceType == System.Net.NetworkInformation.NetworkInterfaceType.Loopback) continue;
                    var properties = nic.GetIPProperties();
                    foreach (var unicast in properties.UnicastAddresses)
                    {
                        var address = unicast.Address;
                        if (address.AddressFamily != System.Net.Sockets.AddressFamily.InterNetwork || System.Net.IPAddress.IsLoopback(address)) continue;
                        if (properties.GatewayAddresses.Count > 0) return address.ToString();
                        any ??= address.ToString();
                    }
                }
                if (any != null) return any;
            }
            catch (Exception)
            {
                // A platform that doesn't say (a phone without the permission): the address is given out by hand
            }
            return "127.0.0.1";
        }

        // ---- What the transport says ----

        void OnData(Connection from, ByteData data, bool asServer)
        {
            if (doing == PurrNetworkAsk.Idle || asServer != (doing == PurrNetworkAsk.Host)) return;
            var length = data.length;
            if (length <= 0 || length > Longest)
            {
                Dropped++; // No session's: as a network drops one
                return;
            }
            var padded = (length + 3) & ~3;
            var need = incomingSize + 8 + padded;
            if (need > incoming.Length)
            {
                if (need > Most)
                {
                    Dropped++;
                    return;
                }
                Array.Resize(ref incoming, Math.Max(need, incoming.Length * 2));
            }
            var peer = asServer ? (uint)from.connectionId : 0u;
            var at = incomingSize;
            incoming[at] = (byte)peer;
            incoming[at + 1] = (byte)(peer >> 8);
            incoming[at + 2] = (byte)(peer >> 16);
            incoming[at + 3] = (byte)(peer >> 24);
            incoming[at + 4] = (byte)length;
            incoming[at + 5] = (byte)(length >> 8);
            incoming[at + 6] = 0;
            incoming[at + 7] = 0;
            Buffer.BlockCopy(data.data, data.offset, incoming, at + 8, length);
            for (var i = length; i < padded; i++) incoming[at + 8 + i] = 0;
            incomingSize = need;
            Received++;
            ReceivedBytes += length;
        }

        void OnConnected(Connection who, bool asServer)
        {
            if (!asServer && doing == PurrNetworkAsk.Join) up = true;
        }

        void OnState(ConnectionState state, bool asServer)
        {
            if (doing == PurrNetworkAsk.Idle || asServer != (doing == PurrNetworkAsk.Host)) return;
            if (state == ConnectionState.Connected) up = true;
            else if (state == ConnectionState.Disconnected) down = true;
        }

        void OnDisconnected(Connection who, DisconnectReason reason, bool asServer)
        {
            if (doing == PurrNetworkAsk.Idle || asServer != (doing == PurrNetworkAsk.Host)) return;
            if (asServer)
            {
                if (named && (uint)who.connectionId == successor) named = false; // Another is named after this frame
                ended.Add(new End { serial = acted, peer = (uint)who.connectionId });
                return;
            }
            down = false; // The reason is this one
            if ((reason == DisconnectReason.Timeout || reason == DisconnectReason.ConnectionFailed) && Waits()) return;
            ended.Add(Lost(reason));
        }

        // A match that changed hands reached for its new host and nothing was there yet: it reaches again half a
        // second on (Move), and that is no end of the match. False for any other connection.
        bool Waits()
        {
            if (!moved || doing != PurrNetworkAsk.Join || up) return false;
            if (again == 0) again = Time.realtimeSinceStartup + 0.5f;
            return true;
        }

        // The connection to the host ended, or was never made: the session's reason for it, in words that say what
        // to do where something can be done
        End Lost(DisconnectReason reason)
        {
            var end = new End { serial = acted, match = true };
            switch (reason)
            {
            case DisconnectReason.Timeout:
                end.reason = PurrDisconnect.TimedOut;
                end.message = up ? $"The host at {joined} stopped responding."
                                 : $"No answer from {joined}. Check the address and port, and that the host has opened its match.";
                break;
            case DisconnectReason.ServerRequest:
                end.reason = up ? PurrDisconnect.ServerLeft : PurrDisconnect.Full;
                end.message = up ? $"The host at {joined} closed the connection."
                                 : $"The host at {joined} refused the connection. It may be full, or use another transport.";
                break;
            case DisconnectReason.ConnectionFailed:
                end.reason = PurrDisconnect.Failed;
                end.message = $"Can't connect to {joined}. Check the address and port, that the host opened its match (Session.Open), and that its firewall and router allow the port.";
                break;
            default:
                end.reason = PurrDisconnect.Failed;
                end.message = $"The transport closed the connection to {joined}.";
                break;
            }
            return end;
        }

        // The transport stopped and gave no reason: a listen that failed, or a transport stopped under the match
        End Stopped()
        {
            var end = new End { serial = acted, match = true, reason = PurrDisconnect.Failed };
            var name = heard != null ? heard.GetType().Name : "The transport";
            if (doing == PurrNetworkAsk.Host)
            {
                end.message = up ? $"{name} stopped listening. Check that its component wasn't disabled."
                    : heard is PurrTransport ? $"{name} couldn't open a room for the match. See the Console for the relay's answer."
                    : $"{name} couldn't listen on port {port.ToString(CultureInfo.InvariantCulture)}. Another program may be using it. Close it, or use another port (Session.Open(port) or the transport's Server Port).";
            }
            else
            {
                end.message = up ? $"{name} lost the connection to {joined}." : $"{name} couldn't reach {joined}. See the Console for details.";
            }
            return end;
        }
    }

    // A runner that is given no network finds one here as the game starts: a Match Transport in the open scenes, else
    // a PurrNet transport, which gets one beside it.
    static class PurrMatchTransports
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            PurrRunner.FindNetwork = Find;
        }

#if UNITY_EDITOR
        [UnityEditor.InitializeOnLoadMethod]
        static void EditorHook()
        {
            PurrRunner.FindTransport = Carrier;
        }

        // What Find has carry the runner's matches, with nothing added and nothing said. A NetworkManager is none
        static Component Carrier(PurrRunner runner)
        {
            foreach (var one in Loaded<PurrMatchTransport>())
            {
                if (one.enabled) return one;
            }
            if (runner.TryGetComponent(out GenericTransport beside) && beside.enabled) return beside;
            if (UnityEngine.Object.FindAnyObjectByType<NetworkManager>() != null) return null;
            GenericTransport only = null;
            foreach (var t in Loaded<GenericTransport>())
            {
                if (!t.enabled) continue;
                if (only != null) return null;
                only = t;
            }
            return only;
        }
#endif

        // Every loaded and active one of a kind, in no order. Unity 6000.5
        // deprecates the overload that takes a sort mode.
        static T[] Loaded<T>() where T : UnityEngine.Object
        {
#if UNITY_6000_5_OR_NEWER
            return UnityEngine.Object.FindObjectsByType<T>();
#else
            return UnityEngine.Object.FindObjectsByType<T>(FindObjectsSortMode.None);
#endif
        }

        static IPurrNetwork Find(PurrRunner runner)
        {
            // A manager can share the runner's GameObject. Its consensus
            // transport must never become a standalone host transport.
            var manager = NetworkManager.main != null ? NetworkManager.main : UnityEngine.Object.FindAnyObjectByType<NetworkManager>();
            if (manager != null && manager.transport is PurrTransport && PurrConsensusNetwork.TryBind(manager, out var consensus))
                return consensus;
            // One the project placed, wherever it is
            // (A component of a scene that is loading is enabled before its OnEnable ran, and isActiveAndEnabled says
            // no until then: the runner starts before every other component)
            PurrMatchTransport first = null;
            var placed = 0;
            foreach (var one in Loaded<PurrMatchTransport>())
            {
                if (!one.enabled) continue;
                first ??= one;
                placed++;
            }
            if (first != null)
            {
                if (placed > 1)
                {
                    Debug.LogWarning($"Purr: the open scenes have {placed} Match Transports, but only " +
                                     $"'{first.name}' is used. Remove or disable the others.", first);
                }
                Keep(runner, first);
                return first;
            }
            // A transport beside the runner is the match's, whatever else the scene has
            if (runner.TryGetComponent(out GenericTransport beside) && beside.enabled) return Add(runner, beside);
            // PurrNet's own manager runs its transport itself, and the match goes on its connection
            if (manager != null) return new PurrManagerNetwork(manager);
            GenericTransport only = null;
            var count = 0;
            foreach (var t in Loaded<GenericTransport>())
            {
                if (!t.enabled) continue;
                only = t;
                count++;
            }
            if (count == 1) return Add(runner, only);
            if (count > 1)
            {
                Debug.LogWarning($"Purr: the open scenes have {count} PurrNet transports and none is chosen for matches, so they use " +
                                 "Purr's own network. Add a Match Transport (PurrNet Cheetah > Match Transport) and set its Transport field.", only);
            }
            return null;
        }

        static IPurrNetwork Add(PurrRunner runner, GenericTransport transport)
        {
            var made = transport.gameObject.AddComponent<PurrMatchTransport>();
            Keep(runner, made);
            return made;
        }

        // The match decides which scenes are loaded, and its network has to outlast the ones it unloads, as the
        // runner does: a transport on a GameObject of its own at a scene's root is kept as the runner is.
        static void Keep(PurrRunner runner, PurrMatchTransport carrier)
        {
            if (!Application.isPlaying) return;
            Stay(carrier.gameObject, runner);
            var transport = carrier.Transport;
            if (transport != null) Stay(transport.gameObject, runner);
        }

        static void Stay(GameObject one, PurrRunner runner)
        {
            if (one == runner.gameObject || one.transform.parent != null || one.scene.name == "DontDestroyOnLoad") return;
            UnityEngine.Object.DontDestroyOnLoad(one);
        }
    }
}
