// Packets (Session.SendPacket, Session.Subscribe) in Unity: what of a scene one holds and what it is on the machine that
// hears it, when in the frame it's heard, and what is said of one that can't be sent. One machine plays here, so what it
// sends is given back to it as another's would come (Echo): two editors tell each other packets in
// unity/tests/transports/project/Assets/Transports/TwoEditorsTests.cs, and how each field goes as bytes is held without
// Unity by compiler/csharp/Cli/PacketsTest.cs.
// The scenes aren't in Build Settings, so they are opened by their paths, which an editor does and a player doesn't.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using PlayerID = PurrNet.PlayerID;
using Session = PurrNet.Cheetah.Session;

namespace Identities.Tests
{
    public class PacketsTests
    {
        public struct Placed : IPacket
        {
            public Vector3 at;
            public Quaternion turn;
            public Color32 color;
            public Vector2Int cell;
            public LayerMask layers;
            public Soldier soldier, nobody;
            public Medic medic;
            public IHittable hittable;
            public List<Soldier> squad;
            public byte[] data;
            public PlayerID player;
        }

        public struct Chosen : IPacket
        {
            public TurretBlueprint blueprint;
            public TurretBlueprint[] others;
        }

        public struct Drawn : IPacket
        {
            public int number;
            public Texture2D picture;
        }

        public struct Tick : IPacket { public int number; }

        // The game's own carrier, which hands back what it took as if another machine had sent it
        sealed class Echo : IPacketCarrier, IDisposable
        {
            readonly IPacketCarrier game = Packets.Carrier;
            readonly Queue<(uint type, byte[] bytes)> came = new Queue<(uint, byte[])>();

            public Echo() => Packets.Carrier = this;
            public void Dispose() => Packets.Carrier = game;

            public bool Send(uint type, uint[] players, int count, byte[] bytes, int size)
            {
                if (!game.Send(type, players, count, bytes, size)) return false;
                came.Enqueue((type, new ReadOnlySpan<byte>(bytes, 0, size).ToArray()));
                return true;
            }

            public int Next(byte[] bytes, out uint sender, out uint type)
            {
                sender = PurrRunner.current.status.player;
                type = 0;
                if (came.Count == 0) return -1;
                var next = came.Dequeue();
                type = next.type;
                next.bytes.CopyTo(bytes, 0);
                return next.bytes.Length;
            }

            public int Run => game.Run;
            public bool OnMain => game.OnMain;
            public void Changed() => game.Changed();
            public uint Type(string name, string shape, out string why) => game.Type(name, shape, out why);
            public bool Hear(uint[] types, int count, out string why) => game.Hear(types, count, out why);
            public uint PlaceOf(PlayerID player) => game.PlaceOf(player);
            public PlayerID PlayerAt(uint place) => game.PlayerAt(place);
            public void Warn(string text) => game.Warn(text);
            public void Error(string text) => game.Error(text);
            public void Threw(Exception thrown, object target) => game.Threw(thrown, target);
        }

        PurrRunner runner;

        IEnumerator Open(string scene)
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode($"Assets/Scenes/{scene}.unity", new LoadSceneParameters(LoadSceneMode.Single));
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static PlayerID Me => Session.players[0]; // It plays alone

        // The match's players are listed as Session.Connected is told, which may be frames after there's something to see
        static IEnumerator Listed() => Until(() => Session.players.Count == 1, 30, "the match to list its player");

        static bool Shown(Component item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Carries nothing, and has the frames it was to send what was written since the match's own
        sealed class FlushedNetwork : MonoBehaviour, IPurrNetworkFlushes
        {
            public readonly List<int> flushed = new List<int>();
            public int Datagram => 0;
            public void BeforeFrame(PurrRunner runner) { }
            public void AfterFrame(PurrRunner runner) { }
            public void Flush(PurrRunner runner) => flushed.Add(Time.frameCount);
            public void Stop(PurrRunner runner) { }
        }

        [UnityTest]
        public IEnumerator APacketGoesInTheFrameItIsSentIn()
        {
            yield return SceneManager.LoadSceneAsync("Assets/Scenes/Arena.unity", LoadSceneMode.Single);
            var made = new GameObject("Purr");
            made.SetActive(false);
            var network = made.AddComponent<FlushedNetwork>();
            runner = made.AddComponent<PurrRunner>();
            made.SetActive(true);
            runner.Request(PurrRequest.Start);
            Assert.AreSame(network, runner.network, "the network beside the runner is its own");
            yield return Listed();
            yield return null;
            network.flushed.Clear();
            yield return null; // From here on this runs after the runner's Update, as a script's Update does
            CollectionAssert.IsEmpty(network.flushed, "a frame in which the game sent no packet");
            var frame = Time.frameCount;
            Assert.IsTrue(Session.SendPacket(new Tick { number = 1 }));
            Assert.IsTrue(Session.SendPacket(new Tick { number = 2 }));
            yield return null;
            yield return null;
            CollectionAssert.AreEqual(new[] { frame }, network.flushed, "what was sent goes once, in its own frame");
        }

        [UnityTest]
        public IEnumerator APacketHoldsWhatIsInTheScene()
        {
            yield return Open("Barracks");
            var medic = GameObject.Find("Medic").GetComponent<Medic>();
            var rookie = GameObject.Find("Rookie").GetComponent<Soldier>();
            var barrel = Object.FindAnyObjectByType<Barrel>();
            yield return Until(() => Shown(medic) && Shown(rookie) && Shown(barrel), 30, "the match to show the barracks");
            yield return Listed();
            var heard = new List<(PlayerID sender, Placed packet)>();
            void Hears(PlayerID sender, Placed packet) => heard.Add((sender, packet));
            var stray = new GameObject("Stray").AddComponent<Soldier>();
            using (new Echo())
            {
                Session.Subscribe<Placed>(Hears);
                try
                {
                    var sent = new Placed
                    {
                        at = new Vector3(1, -2.5f, 3), turn = Quaternion.Euler(10, 20, 30), color = new Color32(1, 2, 3, 4), cell = new Vector2Int(-5, 6), layers = 5,
                        soldier = rookie, medic = medic, hittable = barrel, squad = new List<Soldier> { medic, null, rookie }, data = new byte[] { 9, 8, 7 }, player = Me,
                    };
                    Assert.IsTrue(Session.SendPacket(sent));
                    Assert.AreEqual(0, heard.Count, "it's heard in a frame of the match, not as it's sent");
                    yield return Until(() => heard.Count == 1, 10, "the packet to be heard");
                    var (sender, got) = heard[0];
                    Assert.AreEqual(Me, sender);
                    Assert.AreEqual((sent.at, sent.turn, sent.cell, sent.layers.value, sent.player), (got.at, got.turn, got.cell, got.layers.value, got.player));
                    Assert.AreEqual((sent.color.r, sent.color.g, sent.color.b, sent.color.a), (got.color.r, got.color.g, got.color.b, got.color.a));
                    Assert.AreSame(rookie, got.soldier, "a field that names a simulated class is this machine's object of that entity");
                    Assert.AreSame(medic, got.medic);
                    Assert.AreSame(barrel, got.hittable, "...and one typed by an interface");
                    Assert.IsTrue(ReferenceEquals(got.nobody, null));
                    CollectionAssert.AreEqual(new Soldier[] { medic, null, rookie }, got.squad);
                    CollectionAssert.AreEqual(sent.data, got.data);

                    LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Session\.SendPacket: .*Placed has Stray, which isn't in the match, so it wasn't sent\."));
                    sent.soldier = stray;
                    Assert.IsFalse(Session.SendPacket(sent));
                }
                finally { Session.Unsubscribe<Placed>(Hears); }
            }
            Object.Destroy(stray.gameObject);
        }

        [UnityTest]
        public IEnumerator APacketHoldsTheGamesAssets()
        {
            var basic = AssetDatabase.LoadAssetAtPath<TurretBlueprint>("Assets/Data/Basic.asset");
            var missile = AssetDatabase.LoadAssetAtPath<TurretBlueprint>("Assets/Data/Missile.asset");
            yield return Open("Workshop");
            yield return Until(() => Shown(Object.FindAnyObjectByType<Builder>()), 30, "the match to show the builder");
            var heard = new List<Chosen>();
            void Hears(PlayerID sender, Chosen packet) => heard.Add(packet);
            var made = ScriptableObject.CreateInstance<TurretBlueprint>();
            made.name = "Made in play";
            using (new Echo())
            {
                Session.Subscribe<Chosen>(Hears);
                try
                {
                    Assert.IsTrue(Session.SendPacket(new Chosen { blueprint = missile, others = new[] { basic, null } }));
                    yield return Until(() => heard.Count == 1, 10, "the packet to be heard");
                    Assert.AreSame(missile, heard[0].blueprint);
                    CollectionAssert.AreEqual(new[] { basic, null }, heard[0].others);
                    LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Session\.SendPacket: .*Chosen has Made in play, an asset the game wasn't built with, so it wasn't sent\."));
                    Assert.IsFalse(Session.SendPacket(new Chosen { blueprint = made }));
                }
                finally { Session.Unsubscribe<Chosen>(Hears); }
            }
            Object.Destroy(made);
        }

        [UnityTest]
        public IEnumerator EachHandlerHearsAPacketOnceAFrameUntilItsTakenOff()
        {
            yield return Open("Barracks");
            yield return Listed();
            var heard = new List<int>();
            void Hears(PlayerID sender, Tick tick) => heard.Add(tick.number);
            void Throws(PlayerID sender, Tick tick) => throw new InvalidOperationException("the game's own");
            using (new Echo())
            {
                Session.Subscribe<Tick>(Throws);
                Session.Subscribe<Tick>(Hears);
                try
                {
                    LogAssert.Expect(LogType.Exception, "InvalidOperationException: the game's own");
                    Assert.IsTrue(Session.SendPacket(new Tick { number = 1 }));
                    yield return Until(() => heard.Count == 1, 10, "the packet to be heard");
                    Session.Unsubscribe<Tick>(Throws);
                    Assert.IsTrue(Session.SendPacket(new Tick { number = 2 }, Me));
                    Assert.IsTrue(Session.SendPacket(new Tick { number = 3 }, new List<PlayerID>()), "to nobody, which is no mistake");
                    yield return Until(() => heard.Count == 3, 10, "both to be heard");
                    CollectionAssert.AreEqual(new[] { 1, 2, 3 }, heard);
                }
                finally
                {
                    Session.Unsubscribe<Tick>(Throws);
                    Session.Unsubscribe<Tick>(Hears);
                }
                Session.SendPacket(new Tick { number = 4 });
                for (var i = 0; i < 5; i++) yield return null;
                Assert.AreEqual(3, heard.Count, "one that was taken off hears no more");
            }
            Assert.Throws<ArgumentException>(() => Session.SendPacket(new Drawn { number = 1 }), "an asset the match doesn't have is said by its field");
        }
    }
}
#endif
