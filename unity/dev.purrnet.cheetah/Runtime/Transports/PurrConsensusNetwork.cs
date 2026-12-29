using System;
using System.Reflection;
using PurrNet.Transports;

namespace PurrNet.Cheetah.Unity
{
    // Both roles are clients of the same PurrLay clock. The manager owns start and stop and says which room; purr's
    // own room client (platform/src/consensus.c) reaches it, and the native session owns the simulation and who is in.
    internal sealed unsafe class PurrConsensusNetwork : IConsensusNetwork
    {
        delegate bool Bind(NetworkManager manager, out Func<(int serial, bool create, string room, int port)> request,
            out Action<int, uint, uint> applied, out Action<int, DisconnectReason> close);
        delegate bool BindRouted(NetworkManager manager, out Func<(int serial, bool create, string room, int port)> request,
            out Action<int, uint, uint> applied, out Action<int, DisconnectReason> close,
            out Func<(Uri balancer, string project, string region)> route);
        // Its players and the ones returning are a bit each in 32 bits. The two above have eight of each in one number.
        delegate bool BindWide(NetworkManager manager, out Func<(int serial, bool create, string room, int port)> request,
            out Action<int, uint, uint, uint> applied, out Action<int, DisconnectReason> close,
            out Func<(Uri balancer, string project, string region)> route);
        // A bit each in 64 bits: rooms of up to 64 players
        delegate bool BindSeats(NetworkManager manager, out Func<(int serial, bool create, string room, int port)> request,
            out Action<int, uint, ulong, ulong> applied, out Action<int, DisconnectReason> close,
            out Func<(Uri balancer, string project, string region)> route);

        // With every region to ask for a new room, nearest first where Region is Auto
        delegate bool BindRegions(NetworkManager manager, out Func<(int serial, bool create, string room, int port)> request,
            out Action<int, uint, ulong, ulong> applied, out Action<int, DisconnectReason> close,
            out Func<(Uri balancer, string project, string[] regions)> route);

        // Older PurrNet packages have no mode selector. Discover the optional
        // hook once and use typed delegates for the lifetime of the manager.
        static Bind Find(string name) => (Bind)typeof(NetworkManager)
            .GetMethod(name, BindingFlags.NonPublic | BindingFlags.Instance)?.CreateDelegate(typeof(Bind));
        static readonly Bind extended = Find("BindConsensusV3");
        static readonly Bind bind = extended ?? Find("BindConsensus");
        static readonly Action<PurrTransport, int> reportProtocol = (Action<PurrTransport, int>)typeof(PurrTransport)
            .GetMethod("ReportConsensusProtocol", BindingFlags.NonPublic | BindingFlags.Instance)
            ?.CreateDelegate(typeof(Action<PurrTransport, int>));
        static readonly BindRouted routed = (BindRouted)typeof(NetworkManager)
            .GetMethod("BindConsensusRouted", BindingFlags.NonPublic | BindingFlags.Instance)?.CreateDelegate(typeof(BindRouted));
        static readonly BindWide wide = (BindWide)typeof(NetworkManager)
            .GetMethod("BindConsensusWide", BindingFlags.NonPublic | BindingFlags.Instance)?.CreateDelegate(typeof(BindWide));
        static readonly BindSeats sixtyFour = (BindSeats)typeof(NetworkManager)
            .GetMethod("BindConsensusSeats", BindingFlags.NonPublic | BindingFlags.Instance)?.CreateDelegate(typeof(BindSeats));
        static readonly BindRegions everyRegion = (BindRegions)typeof(NetworkManager)
            .GetMethod("BindConsensusRegions", BindingFlags.NonPublic | BindingFlags.Instance)?.CreateDelegate(typeof(BindRegions));
        // How many players the installed PurrNet can be told of
        static readonly uint seatsMost = everyRegion != null || sixtyFour != null ? 64u : wide != null ? 32u : extended != null || routed != null ? 8u : 2u;

        internal static bool TryBind(NetworkManager manager, out IPurrNetwork network)
        {
            network = null;
            Func<(Uri balancer, string project, string region)> route = null;
            Func<(Uri, string, string[])> regions = null;
            Func<(int, bool, string, int)> request;
            Action<int, uint, ulong, ulong> applied;
            Action<int, DisconnectReason> close;
            if (everyRegion != null)
            {
                if (!everyRegion(manager, out request, out applied, out close, out regions)) return false;
            }
            else if (sixtyFour != null)
            {
                if (!sixtyFour(manager, out request, out applied, out close, out route)) return false;
            }
            else if (wide != null)
            {
                // Its rooms are of 32 players at most (seatsMost): the high bits are never set
                if (!wide(manager, out request, out var told, out close, out route)) return false;
                applied = (attempt, player, roster, returning) => told(attempt, player, (uint)roster, (uint)returning);
            }
            else
            {
                Action<int, uint, uint> narrow;
                if (routed != null)
                {
                    if (!routed(manager, out request, out narrow, out close, out route)) return false;
                }
                else if (bind == null || !bind(manager, out request, out narrow, out close)) return false;
                applied = (attempt, player, roster, returning) => narrow(attempt, player, (uint)(roster | returning << 8));
            }
            if (route != null)
                regions = () =>
                {
                    var (balancer, project, region) = route();
                    return (balancer, project, region == null ? null : new[] { region });
                };
            network = new PurrConsensusNetwork(manager, request, applied, close, regions);
            return true;
        }

        readonly NetworkManager manager;
        readonly Func<(int serial, bool create, string room, int port)> request;
        readonly Action<int, uint, ulong, ulong> applied;
        readonly Action<int, DisconnectReason> close;
        readonly Func<(Uri balancer, string project, string[] regions)> route;
        bool reported;
        int attempt;
        uint serial, entered; // The match's asking, and the one that has its room
        bool detached;
        string start;

        public string Project { get; private set; }
        public bool Local { get; private set; }

        PurrConsensusNetwork(NetworkManager manager, Func<(int, bool, string, int)> request,
            Action<int, uint, ulong, ulong> applied, Action<int, DisconnectReason> close, Func<(Uri, string, string[])> route)
        {
            this.manager = manager;
            this.request = request;
            this.applied = applied;
            this.close = close;
            this.route = route;
        }

        public int Datagram => 1200;

        public string Start
        {
            get
            {
                if (manager == null) return null;
                var next = request();
                if (next.serial == 0) return null;
                if (attempt != next.serial)
                {
                    if (attempt != 0) return null;
                    attempt = next.serial;
                    start = "--join " + next.room;
                }
                return start;
            }
        }

        public bool Opens => manager != null && request().create;

        bool Current => manager != null && manager.transport is PurrTransport && attempt != 0 &&
                        request().serial == attempt;

        public void BeforeFrame(PurrRunner runner)
        {
            runner.NetworkState(out var state);
            if (state.Ask == PurrNetworkAsk.Idle) return;
            if (!Current)
            {
                runner.NetworkFailed(state.serial, PurrDisconnect.Left, "");
                return;
            }
            if (state.Ask != PurrNetworkAsk.Join || (serial != 0 && serial != state.serial))
            {
                runner.NetworkFailed(state.serial, PurrDisconnect.Failed,
                    "Use NetworkManager to start a new consensus room.");
                return;
            }
            serial = state.serial;
            Authenticated(runner);
        }

        // One set while the match runs refuses it too
        bool Authenticated(PurrRunner runner)
        {
            if (PurrAuthentication.Named == null && manager.authenticator == null) return false;
            runner.NetworkFailed(serial, PurrDisconnect.Denied,
                "A server authenticator requires Player Hosted. The consensus relay cannot validate it.");
            return true;
        }

        public void AfterFrame(PurrRunner runner)
        {
            if (attempt == 0) return;
            runner.NetworkState(out var state);
            detached = state.Ask != PurrNetworkAsk.Join;
            if (detached || entered == state.serial || !Current) return;
            serial = entered = state.serial;
            if (Authenticated(runner)) return;
            if (state.port > seatsMost)
            {
                runner.NetworkFailed(serial, PurrDisconnect.Failed, $"This game takes up to {state.port} players and the installed PurrNet " +
                    $"plays Consensus with up to {seatsMost}. Update PurrNet, or set Max players to {seatsMost} or fewer in Project Settings > PurrNet Cheetah > Match (or maxPlayers in [assembly: Settings]).");
                return;
            }
            var room = request();
            // PurrNet captured the endpoint and active project before raising Connecting.
            var (balancer, project, regions) = route == null ? default : route();
            Project = project ?? "";
            Local = balancer != null && balancer.Scheme == "http";
            // A line each: a name with a line of its own in it is no name of a room, which the match is told
            var lines = (room.room ?? "").Replace('\n', ' ') + "\n" + balancer?.GetLeftPart(UriPartial.Authority) + "\n" + Project;
            if (regions != null)
                foreach (var region in regions) lines += "\n" + region;
            if (!runner.ConsensusRoom(serial, lines, room.port, room.create))
                runner.NetworkFailed(serial, PurrDisconnect.Failed, "The room couldn't be asked for. Leave it and start it again.");
        }

        public void Applied(PurrRunner runner, in PurrEmbedStatus status)
        {
            if (attempt == 0) return;
            if (status.state == (uint)PurrSessionState.Offline)
            {
                Finish((PurrDisconnect)status.reason switch
                {
                    PurrDisconnect.Left => DisconnectReason.ClientRequest,
                    PurrDisconnect.TimedOut => DisconnectReason.Timeout,
                    PurrDisconnect.Ended => DisconnectReason.ServerRequest,
                    _ => DisconnectReason.ConnectionFailed
                });
            }
            else if (detached || !Current) Finish(DisconnectReason.ClientRequest);
            else if (status.state == (uint)PurrSessionState.Connected)
            {
                // Even when several changes arrive together, each comes after the runner has refreshed its views
                uint way;
                while (Current && (way = runner.ConsensusRoster(out var active, out var returning)) != 0)
                {
                    if (!reported) reportProtocol?.Invoke((PurrTransport)manager.transport, (int)way);
                    reported = true;
                    applied(attempt, status.player, active, returning);
                }
            }
        }

        void Finish(DisconnectReason reason)
        {
            int id = attempt;
            reported = false;
            serial = entered = 0;
            detached = false;
            attempt = 0;
            start = null;
            if (manager != null && id != 0) close(id, reason);
        }

        // The runner asked the match to leave just before this, and its goodbye is on the way to the relay.
        public void Stop(PurrRunner runner) => Finish(DisconnectReason.ClientRequest);
    }
}
