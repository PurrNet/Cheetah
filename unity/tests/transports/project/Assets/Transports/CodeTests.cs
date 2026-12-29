// A match opened by a name of the game's, Session.OpenAsync(code: "Friday Night"), on PurrNet's transports: Purr
// Transport's room has it as it was written, a taken one says so and the match goes on, and the project's own Room Name
// is there again for the next match. UDP Transport's matches are joined by an address and can't have one. The relay's
// balancer is a stand-in on the loopback address (Balancer), which gives out no room: what follows a room that opened is
// the relay's test (TwoEditorsTests.cs).

using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine.TestTools;
using Session = PurrNet.Cheetah.Session;

namespace MatchTransportTests
{
    [Category("OneEditor")]
    public class CodeTests : MatchFixture
    {
        // What Purr Transport asks its master server: a room to host (/allocate_ws) and one to join (/join), by the
        // name in its header. `rooms` are other machines'. None is ever given out: a new one is refused for another reason
        sealed class Balancer : IDisposable
        {
            public readonly List<string> rooms = new List<string>();
            readonly List<string> asked = new List<string>();
            readonly HttpListener site = new HttpListener();
            public readonly string address;

            public Balancer()
            {
                var free = new TcpListener(IPAddress.Loopback, 0);
                free.Start();
                address = $"http://127.0.0.1:{((IPEndPoint)free.LocalEndpoint).Port}/";
                free.Stop();
                site.Prefixes.Add(address);
                site.Start();
                site.BeginGetContext(Answer, null);
            }

            public string[] Asked
            {
                get { lock (asked) return asked.ToArray(); }
            }

            void Answer(IAsyncResult result)
            {
                try
                {
                    var one = site.EndGetContext(result);
                    var name = one.Request.Headers["name"];
                    var path = one.Request.Url.AbsolutePath;
                    lock (asked) asked.Add(path + " " + name);
                    var there = rooms.Contains(name);
                    var (status, text) = path == "/join" ? there ? (200, "{}") : (404, "{\"error\":\"Room not found\"}")
                        : there ? (409, "{\"error\":\"The room is in use\",\"code\":\"room_in_use\"}")
                        : (409, "{\"error\":\"Too many players\",\"code\":\"players_exceeded\"}");
                    one.Response.StatusCode = status;
                    var bytes = Encoding.UTF8.GetBytes(text);
                    one.Response.OutputStream.Write(bytes, 0, bytes.Length);
                    one.Response.Close();
                    site.BeginGetContext(Answer, null);
                }
                catch (Exception e) when (e is HttpListenerException || e is ObjectDisposedException || e is InvalidOperationException)
                {
                    // It was closed
                }
            }

            public void Dispose() => site.Close();
        }

        PurrTransport Room(Balancer balancer, string own)
        {
            Relayed(balancer.address, null);
            var relay = (PurrTransport)carried;
            relay.roomName = own;
            relay.SetServer(new RelayServer { region = "local", host = "127.0.0.1" });
            return relay;
        }

        [UnityTest]
        public IEnumerator AMatchJoinedByAddressTakesNoCode()
        {
            yield return Play(() => Loopback(FreePort()));
            LogAssert.ignoreFailingMessages = true; // The Console says it too
            var coded = Session.OpenAsync(code: "Friday Night");
            yield return Until(() => coded.IsCompleted, 10, "the open to fail");
            Assert.IsFalse(coded.Result.ok);
            StringAssert.Contains("the game's own network names its matches, so it takes no room code", coded.Result.message);
            Assert.AreEqual(0, carrier.Listens, "nothing listened for it");
            Assert.IsTrue(runner.status.server != 0 && runner.status.open == 0 && Shown(launcher), "the match goes on, closed to others");
            // Without a code it opens
            var plain = Session.OpenAsync();
            yield return Until(() => plain.IsCompleted, 10, "the match to open");
            Assert.IsTrue(plain.Result.ok, plain.Result.message);
            StringAssert.Contains(":" + udp.serverPort, plain.Result.room);
        }

        [UnityTest]
        public IEnumerator ANameAnotherRoomHasIsSaid()
        {
            using var balancer = new Balancer();
            balancer.rooms.Add("Friday Night");
            PurrTransport relay = null;
            yield return Play(() => relay = Room(balancer, "MyRoom"));
            LogAssert.ignoreFailingMessages = true;
            var taken = Session.OpenAsync(code: "Friday Night");
            yield return Until(() => taken.IsCompleted, 30, "the open to fail");
            Assert.IsFalse(taken.Result.ok);
            StringAssert.StartsWith("Another room already has the code Friday Night.", taken.Result.message);
            // (PurrNet 1.26 asks for a room ten times before it gives up)
            CollectionAssert.AreEqual(new[] { "/allocate_ws Friday Night", "/join Friday Night" }, balancer.Asked.Distinct().ToArray());
            Assert.IsTrue(runner.status.server != 0 && runner.status.open == 0 && Shown(launcher), "the match goes on, closed to others");
            // Names are exact: this one is nobody's. Refused for anything else, it isn't said to be taken, and the match
            // ends as it does with no code
            var refused = Session.OpenAsync(code: "friday night");
            yield return Until(() => refused.IsCompleted, 30, "the open to fail");
            Assert.IsFalse(refused.Result.ok);
            StringAssert.Contains("couldn't open a room for the match", refused.Result.message);
            CollectionAssert.Contains(balancer.Asked, "/allocate_ws friday night");
            // The next one opened without a code has the transport's own room
            runner.Request(PurrRequest.Start);
            yield return Until(() => Shown(ShownLauncher()?.gameObject), 30, "the next match");
            var own = Session.OpenAsync();
            yield return Until(() => own.IsCompleted, 30, "the open to fail");
            Assert.AreEqual("/allocate_ws MyRoom", balancer.Asked[balancer.Asked.Length - 1], string.Join(", ", balancer.Asked));
            Assert.AreEqual("MyRoom", relay.roomName);
        }

        // A room joined is no room of this machine's: the next match it opens is in the transport's own, as before
        [UnityTest]
        public IEnumerator ARoomJoinedLeavesTheTransportsOwnName()
        {
            using var balancer = new Balancer();
            PurrTransport relay = null;
            yield return Play(() => relay = Room(balancer, "MyRoom"));
            LogAssert.ignoreFailingMessages = true;
            Session.Join("Lobby");
            yield return Until(() => Array.IndexOf(balancer.Asked, "/join Lobby") >= 0, 10, "the room to be asked for");
            Assert.AreEqual("Lobby", relay.roomName);
            runner.Request(PurrRequest.Start);
            yield return Until(() => Shown(ShownLauncher()?.gameObject), 30, "a match of this machine's");
            var own = Session.OpenAsync();
            yield return Until(() => own.IsCompleted, 30, "the open to fail");
            var asked = string.Join(", ", balancer.Asked);
            StringAssert.Contains("/allocate_ws MyRoom", asked);
            StringAssert.DoesNotContain("/allocate_ws Lobby", asked);
            Assert.AreEqual("MyRoom", relay.roomName);
        }

        // Games from before codes choose their room by the transport's Room Name: one the game sets is the next match's,
        // even where it's the name of the room it just tried to join
        [UnityTest]
        public IEnumerator ANameTheGameSetsIsItsRoomsAfterJoiningThatOne()
        {
            using var balancer = new Balancer();
            PurrTransport relay = null;
            yield return Play(() => relay = Room(balancer, "MyRoom"));
            LogAssert.ignoreFailingMessages = true;
            Session.Join("Lobby");
            yield return Until(() => Array.IndexOf(balancer.Asked, "/join Lobby") >= 0, 10, "the room to be asked for");
            runner.Request(PurrRequest.Start);
            yield return Until(() => Shown(ShownLauncher()?.gameObject), 30, "a match of this machine's");
            relay.roomName = "Lobby";
            var own = Session.OpenAsync();
            yield return Until(() => own.IsCompleted, 30, "the open to fail");
            var asked = string.Join(", ", balancer.Asked);
            StringAssert.Contains("/allocate_ws Lobby", asked);
            StringAssert.DoesNotContain("/allocate_ws MyRoom", asked);
            Assert.AreEqual("Lobby", relay.roomName);
        }
    }
}
