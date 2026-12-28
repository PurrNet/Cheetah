// What the transports' tests share: the identities project's scene with what a test adds to it, a runner made for it
// as Play makes one, what the game said in the Console, and waits by the clock (a batch editor with no graphics runs
// thousands of frames a second).

using System;
using System.Collections;
using System.Collections.Generic;
using System.Net;
using System.Net.Sockets;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    public abstract class MatchFixture
    {
        protected const string Arena = "Assets/Scenes/Arena.unity";

        protected PurrRunner runner;
        protected GameObject launcher;
        protected GenericTransport carried; // The transport under the adapter: PurrNet's UDP, or the tests' own TCP
        protected UDPTransport udp;
        protected TcpCarrier tcp;
        protected LoopbackMatchTransport carrier;
        protected ITransport Net => carried.transport;
        readonly List<string> said = new List<string>();
        readonly List<GameObject> made = new List<GameObject>();

        [SetUp]
        public void Hear()
        {
            said.Clear();
            Application.logMessageReceived += Heard;
        }

        [UnityTearDown]
        public IEnumerator End()
        {
            Application.logMessageReceived -= Heard;
            LogAssert.ignoreFailingMessages = false;
            if (runner != null) Object.Destroy(runner.gameObject);
            foreach (var one in made)
            {
                if (one != null) Object.Destroy(one);
            }
            made.Clear();
            runner = null;
            carried = null;
            udp = null;
            tcp = null;
            carrier = null;
            yield return null;
        }

        void Heard(string text, string stack, LogType type) => said.Add(text);

        // The game, or anything else, said a line with `part` in it
        protected bool Said(string part) => Line(part) != null;

        // How many of the game's lines so far have `part`, and the last of them that does
        protected int Times(string part)
        {
            var times = 0;
            foreach (var line in said)
            {
                if (line.Contains(part)) times++;
            }
            return times;
        }

        protected string Last(string part)
        {
            string last = null;
            foreach (var line in said)
            {
                if (line.Contains(part)) last = line;
            }
            return last;
        }

        protected string Line(string part)
        {
            foreach (var line in said)
            {
                if (line.Contains(part)) return line;
            }
            return null;
        }

        protected string Everything => string.Join("\n", said);

        protected GameObject Make(string name)
        {
            var one = new GameObject(name);
            made.Add(one);
            return one;
        }

        // PurrNet's UDP Transport on a GameObject of its own, with the Match Transport the tests use beside it; or,
        // `reliable`, the tests' own carrier with one reliable channel in the UDP Transport's place
        protected void Loopback(ushort port, int loss = 0, int delayLeast = 0, int delayMost = 0, bool reliable = false)
        {
            var network = Make("Network");
            if (reliable)
            {
                carried = tcp = network.AddComponent<TcpCarrier>();
                carrier = network.AddComponent<LoopbackMatchTransport>();
                return;
            }
            carried = udp = network.AddComponent<UDPTransport>();
            udp.serverPort = port;
            if (loss > 0 || delayMost > 0)
            {
                udp.networkSimulation = new NetworkSimulation
                {
                    simulatePacketLoss = loss > 0, packetLossChance = loss,
                    simulateLatency = delayMost > 0, minLatency = delayLeast, maxLatency = delayMost,
                };
            }
            carrier = network.AddComponent<LoopbackMatchTransport>();
        }

        // PurrNet's Purr Transport with the Match Transport beside it: a room on a relay, which is outside this
        // machine. Only the relay's test makes one, and that runs only where the owner said so
        // (unity/tests/transports.mjs --relay). "default" is the master server PurrNet ships with.
        protected void Relayed(string master, string key)
        {
            var network = Make("Network");
            var relay = network.AddComponent<PurrTransport>();
            // This trial exercises the original player server. Older PurrNet
            // versions have no switch and always take that path.
            var mode = typeof(PurrTransport).GetField("_hostingMode",
                System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
            if (mode != null) mode.SetValue(relay, Enum.Parse(mode.FieldType, "PlayerHosted"));
            if (!string.IsNullOrEmpty(master) && master != "default") relay.masterServer = master;
            if (!string.IsNullOrEmpty(key)) relay.projectKey = key;
            carried = relay;
            carrier = network.AddComponent<LoopbackMatchTransport>();
        }

        // The scene, what `scene` adds to it, then a runner as Play makes one for a scene of simulated classes
        // (PurrIdentities.RunnerForOpenScenes), with what `beside` adds to its GameObject before it starts and
        // what `before` sets on it
        protected IEnumerator Play(Action scene, Action<GameObject> beside = null, float keepSeconds = 10, Action<PurrRunner> before = null)
        {
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Single);
            // From here a frame that comes seconds late is known (FrameWatch.cs): kept across the scenes a match loads
            var watch = Make("Frames");
            Object.DontDestroyOnLoad(watch);
            watch.AddComponent<FrameWatch>();
            launcher = GameObject.Find("Launcher");
            Assert.IsNotNull(launcher, "the Arena scene has a Launcher");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            scene?.Invoke();
            var purr = new GameObject("Purr");
            purr.SetActive(false);
            beside?.Invoke(purr);
            runner = purr.AddComponent<PurrRunner>();
            runner.keepSeconds = keepSeconds;
            before?.Invoke(runner);
            purr.SetActive(true);
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the launch before this one made");
            runner.Request(PurrRequest.Start);
            yield return Until(() => Shown(launcher), 60, "the match to show the scene's Launcher");
        }

        protected static bool Shown(GameObject item)
        {
            return item != null && item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        // The loaded instances of the game's scene
        protected static int Instances()
        {
            var count = 0;
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded && scene.path == Arena) count++;
            }
            return count;
        }

        // The worlds the server sent this machine after the first, by why (PurrEmbedStatus): a resync after a tick
        // that came out otherwise here, a world resend with nothing wrong with the one it had
        protected string WorldsAgain()
        {
            return $"{runner.status.resyncs} resyncs and {runner.status.worldResends} world resends";
        }

        // Every Launcher there is, shown or not, in whichever scene
        protected static int Launchers()
        {
            return SceneObjects.All<Identities.Launcher>(inactive: true).Length;
        }

        // The scene's Launcher as the match shows it now. A machine that joins another's match is shown that match's
        // own instance of the scene, which the runner loads; the instance it played alone in goes as that one comes.
        protected static Identities.Launcher ShownLauncher()
        {
            foreach (var one in SceneObjects.All<Identities.Launcher>())
            {
                if (Shown(one.gameObject) && one.entity != default) return one;
            }
            return null;
        }

        protected IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}. What was said meanwhile:\n{Everything}");
                yield return null;
            }
        }

        protected static IEnumerator Seconds(float seconds)
        {
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < seconds) yield return null;
        }

        // A UDP port on the loopback address that nothing has now: bound to find it, and let go
        protected static ushort FreePort()
        {
            using var socket = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
            socket.Bind(new IPEndPoint(IPAddress.Loopback, 0));
            return (ushort)((IPEndPoint)socket.LocalEndPoint).Port;
        }

        // Holds `port` on the loopback address so nothing else binds it, until disposed
        protected static Socket Hold(ushort port)
        {
            var socket = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
            socket.ExclusiveAddressUse = true;
            socket.Bind(new IPEndPoint(IPAddress.Loopback, port));
            return socket;
        }
    }
}
