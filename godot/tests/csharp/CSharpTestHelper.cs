using Godot;
using System.Collections.Generic;
using PurrNet.Cheetah;

// Plain Godot test helper compiled into DemoCSharp.dll during live C# tests (not a simulated script).
// Bridges C# Match/Session APIs to headless GDScript SceneTree test runners so tests verify the live
// PurrGodotBridge directly inside Godot 4 .NET.
public partial class CSharpTestHelper : Node
{
    [Worker]
    static PurrTask<float[]> BuildHeights(float[] values)
    {
        for (int i = 0; i < values.Length; i++) values[i] *= 3f;
        return values;
    }

    PurrTask<float[]> work;

    public void BeginWorker()
    {
        var xs = new float[] { 1, 7 };
        work = BuildHeights(xs).With(WorkerPriority.Urgent);
        xs[0] = 50;
        BuildHeights(xs).Cancel();
    }

    public bool WorkerDone() => work.GetAwaiter().IsCompleted;
    public bool WorkerGood() => work.GetAwaiter().GetResult()[0] == 3;

    // Lists as long as a terrain's, which worker.gd takes back and times
    [Worker]
    static PurrTask<float[]> Ramp(int count)
    {
        var made = new float[count];
        for (int i = 0; i < made.Length; i++) made[i] = i * 0.5f;
        return made;
    }

    [Worker]
    static PurrTask<List<Vector3>> Points(int count)
    {
        var made = new List<Vector3>();
        for (int i = 0; i < count; i++) made.Add(new Vector3(i, 2f, -1f));
        return made;
    }

    // Comes as a packed array too, and a set takes its elements one at a time
    [Worker]
    static PurrTask<HashSet<int>> Odd(int count)
    {
        var made = new HashSet<int>();
        for (int i = 0; i < count; i++) made.Add(i * 2 + 1);
        return made;
    }

    PurrTask<HashSet<int>> odd;
    public void BeginOdd(int count) => odd = Odd(count);
    public bool OddGood(int count)
    {
        var made = odd.GetAwaiter().GetResult();
        return made.Count == count && made.Contains(count * 2 - 1) && !made.Contains(2);
    }

    PurrTask<float[]> ramp;
    PurrTask<List<Vector3>> points;

    public void BeginRamp(int count) => ramp = Ramp(count);
    public void BeginPoints(int count) => points = Points(count);
    public bool RampGood(int count)
    {
        var made = ramp.GetAwaiter().GetResult();
        return made.Length == count && made[count - 1] == (count - 1) * 0.5f;
    }
    public bool PointsGood(int count)
    {
        var made = points.GetAwaiter().GetResult();
        return made.Count == count && made[count - 1] == new Vector3(count - 1, 2f, -1f);
    }

    [Native]
    public static float ScaleNative(float[] xs)
    {
        for (int i = 0; i < xs.Length; i++) xs[i] *= 2f;
        return xs[xs.Length]; // Cheetah returns zero. Running this as C# would throw.
    }

    public bool NativeCheck()
    {
        var xs = new float[] { 0.25f, -2f };
        return ScaleNative(xs) == 0f && xs[0] == 0.5f && xs[1] == -4f && ScaleNative(System.Array.Empty<float>()) == 0f;
    }

    public bool JoinRoom(string code) => Session.Join(code);
    public string JoinedRoom() => Session.Room;

    public long OwnerNumber(Player player) => unchecked((long)player.OwnerId.Id);

    public int PlayerCount() => Match.FindAll<Player>().Count;

    public int OwnerPlayerCount()
    {
        int n = 0;
        foreach (var p in Match.FindAll<Player>())
            if (p.IsOwner) n++;
        return n;
    }

    // This machine's player node, by each way to ask for it, after Arena.Praise(4) from this machine
    public string PlayerFailure(Arena arena)
    {
        if (!Match.TryGetLocalPlayer<Player>(out var mine)) return "Match.TryGetLocalPlayer found no player";
        if (!Match.TryGetPlayer<Player>(mine.OwnerId, out var owned) || owned != mine) return "Match.TryGetPlayer did not find the local player by its owner";
        if (Match.TryGetPlayer<Player>(default, out _)) return "Match.TryGetPlayer found a player for nobody";
        var all = Match.AllPlayers<Player>();
        if (System.Array.IndexOf(all, mine) < 0) return $"Match.AllPlayers gave {all.Length} players and not the local one";
        if (all != Match.AllPlayers<Player>()) return "Match.AllPlayers made a new array of the same players";
        if (arena.Praised != 1 || mine.Score != 4) return $"[Sender] Player did not give the command its sender's player: praised {arena.Praised}, score {mine.Score}";
        return "";
    }
    public void Praise(Arena arena) => arena.Praise(4);

    public int TargetCount() => Match.FindAll<Target>().Count;
    static readonly System.Collections.Generic.HashSet<Crate> Viewed = new();
    [View] static void Show(Crate crate) => Viewed.Add(crate);
    public int ViewedCrates() => Viewed.Count;
    public int CrateCount() => Match.FindAll<Crate>().Count;
    public int BulletCount() => Match.FindAll<Bullet>().Count;
    public int ArenaCount() => Match.FindAll<Arena>().Count;
    public int MatchTick() => Match.Tick;
    public int ScoreboardRestarts() => Scoreboard.Restarts;
    public int ScoreboardPlayers() => Scoreboard.Players;

    int tallyStage;
    public void SendTally(Arena arena, bool online)
    {
        if (tallyStage == 0)
        {
            Tally.Sum(new List<int>());
            arena.ClaimOrders();
            tallyStage = 1;
        }
        else if (tallyStage == 1 && arena.IsOwner)
        {
            arena.QueueOrders(new BuildOrder { Kind = BuildKind.Tower, Quantity = 5 }, new List<BuildOrder>
            {
                new BuildOrder { Kind = BuildKind.Mill, Quantity = 3 },
                new BuildOrder { Kind = BuildKind.Tower, Quantity = 7 }
            });
            tallyStage = 2;
        }
        else if (tallyStage == 2 && arena.OrderBatches > 0 && (!online || !arena.IsOwner))
        {
            if (online)
                arena.QueueOrders(new BuildOrder { Kind = BuildKind.Mill, Quantity = 9 }, new List<BuildOrder>());
            // A verified reply to the following command puts the rejected request behind us.
            Tally.Sum(new List<int> { 2, 3, 4 });
            tallyStage = 3;
        }
    }

    public string TallyFailure(Arena arena, long sender, bool expectOwner)
    {
        if (Tally.Reports != $"{sender}/0/0/0 {sender}/3/9/234 ")
            return $"Expected empty and [2,3,4] from {sender}, got '{Tally.Reports}' (stage {tallyStage})";
        if (Arena.VerifiedTallies != 14 || arena.TalliesShown != 14)
            return $"Expected the verified broadcasts for 0 and 3 items once each (14), got {Arena.VerifiedTallies} in C# and {arena.TalliesShown} in the view";
        if (arena.OrderBatches != 1 || arena.OrderCount != 2 || arena.OrderTrace != 251327 || arena.OrderedBy.Id != (ulong)sender)
            return $"Expected one order batch 25/13/27 from {sender}, got {arena.OrderBatches} batches, count {arena.OrderCount}, trace {arena.OrderTrace}, sender {arena.OrderedBy.Id}";
        if (arena.IsOwner != expectOwner)
            return $"Expected IsOwner={expectOwner} on the order queue, got {arena.IsOwner}";
        return "";
    }

    // Measure the intercepted calls after warm-up, excluding construction of the caller's lists.
    public string CommandAllocations(Arena arena)
    {
        var values = new List<int> { 2, 3, 4 };
        var first = new BuildOrder { Kind = BuildKind.Tower, Quantity = 5 };
        var rest = new List<BuildOrder> { first, first };
        Tally.Single(9);
        Tally.Sum(values);
        arena.QueueOrders(first, rest);
        long start = System.GC.GetAllocatedBytesForCurrentThread();
        Tally.Single(9);
        long scalar = System.GC.GetAllocatedBytesForCurrentThread();
        Tally.Sum(values);
        long list = System.GC.GetAllocatedBytesForCurrentThread();
        arena.QueueOrders(first, rest);
        long orders = System.GC.GetAllocatedBytesForCurrentThread();
        return $"managed bytes per submission, int {scalar - start}, List<int> {list - scalar}, BuildOrder + List<BuildOrder> {orders - list}";
    }

    public void SetTimeTravel(float seconds) => Session.SetTimeTravel(seconds);
    public bool Pause() => Session.Pause();
    public bool Resume() => Session.Resume();
    public bool Step() => Session.Step();
    public bool ShowTick(int tick) => Session.ShowTick(tick);
    public bool ContinueFromHere() => Session.ContinueFromHere();
    public byte[] Recording() => Session.Recording();
    public bool Replay(byte[] bytes) => Session.Replay(bytes);
    public void EndReplay() => Session.EndReplay();
    public byte[] InspectPacket() => Session.InspectPacket();
    public void SetCorrectionSmoothing(float scale) => Session.CorrectionSmoothing = scale;
    public float GetCorrectionSmoothing() => Session.CorrectionSmoothing;
    public string LateJoin(int how, int limit)
    {
        Session.LateJoiners = how < 0 ? null : (LateJoiners)how;
        if (limit > 0) Session.LateJoinLimit = limit;
        return $"{(Session.LateJoiners is LateJoiners now ? now.ToString() : "null")} {Session.LateJoinLimit} {Session.JoinProgress}";
    }
    public void SetSeparateThread(bool on) => Session.SeparateThread = on;
    public void SetDesyncCheck(bool on) => Session.SetDesyncCheck(on);
    public byte[] SaveCheckpoint() => Session.SaveCheckpoint();
    public bool LoadCheckpoint(byte[] bytes) => Session.LoadCheckpoint(bytes);

    public Godot.Collections.Dictionary TravelDict()
    {
        var t = Session.Travel();
        return new Godot.Collections.Dictionary
        {
            ["state"] = t.State,
            ["first"] = t.First,
            ["kept"] = t.Kept,
            ["last"] = t.Last,
            ["shown"] = t.Shown,
            ["tick_rate"] = t.TickRate,
            ["paused"] = t.Paused,
            ["replaying"] = t.Replaying,
            ["playing"] = t.Playing,
            ["checked"] = t.Checked,
            ["differs"] = t.Differs,
            ["hash"] = t.Hash ?? "",
            ["expected"] = t.Expected ?? "",
            ["got"] = t.Got ?? "",
            ["refused"] = t.Refused ?? "",
        };
    }
}
