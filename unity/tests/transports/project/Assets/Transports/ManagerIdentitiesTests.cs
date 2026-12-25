// PurrNet's own components on simulated objects, in a match of two editors on a NetworkManager each
// (ManagerTests.cs's fixture): a NetworkBehaviour with RPCs on the scene's Launcher and on every Ball the match
// spawns, and a NetworkTransform on the Launcher, which is refused. The package spawns them by hand as the match
// shows each object (PurrManagerNetwork's identities): the server's and the
// client's have one id, RPCs go both ways, and PurrNet's cleanup after a stop takes none of the match's objects.
// Started together by unity/tests/transports.mjs (--only manager-identities).

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Reflection;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    public abstract class ManagerIdentitiesFixture : ManagerFixture
    {
        // The players the runner's Inspector lists: a guest has the host too, whose join it never heard
        protected void BothPresent(PlayerID me)
        {
            var places = new List<uint>();
            Assert.IsTrue(runner.PlayersPresent(places), "the match says who is in it");
            Assert.AreEqual(2, places.Count);
            CollectionAssert.Contains(places, runner.status.player);
            Assert.AreEqual(me.ToString(), runner.PurrNetIdOf(runner.status.player));
            Assert.AreEqual(runner.status.server == 1 ? 0 : (int)runner.status.pingMs, runner.ping);
        }

        protected Chatter chat;
        protected NetworkTransform placed;
        GameObject shelf;

        // What a project's scene and prefab would have saved in them, added before PurrNet starts: a Chatter and a
        // NetworkTransform on the Launcher, and a Chatter on the Ball the match spawns (a copy of the prefab with
        // one more component, which the runner is told is the Ball's prefab)
        protected void Chatting()
        {
            Chatter.ballsWhispered = Chatter.ballsEchoed = 0;
            chat = Saved(launcher.AddComponent<Chatter>());
            placed = Saved(launcher.AddComponent<NetworkTransform>());
            const string path = "Assets/Prefabs/Ball.prefab";
            var asset = UnityEditor.AssetDatabase.LoadAssetAtPath<GameObject>(path);
            Assert.IsNotNull(asset, "the game has a Ball prefab");
            shelf = new GameObject("Shelf");
            shelf.SetActive(false); // Nothing under it wakes
            Object.DontDestroyOnLoad(shelf);
            var ball = Object.Instantiate(asset, shelf.transform);
            ball.name = asset.name;
            ball.AddComponent<Chatter>().ball = true;
            runner.prefabs.Add(new PurrPrefabLink { guid = UnityEditor.AssetDatabase.AssetPathToGUID(path), prefab = ball });
            LogAssert.Expect(LogType.Error, new Regex("has a NetworkTransform, but the match already moves it"));
        }

        // A component a scene or a prefab has saved in it has its lists made as Unity loads it, and one added while
        // playing has none: PurrNet reads this one of every identity as a player leaves (the Ball's copies are
        // made by Instantiate, which makes them)
        static T Saved<T>(T identity) where T : NetworkIdentity
        {
            var children = typeof(NetworkIdentity).GetField("_directChildren", BindingFlags.Instance | BindingFlags.NonPublic);
            if (children == null) throw new MissingFieldException("PurrNet's NetworkIdentity has no _directChildren in this version: the test makes it as a saved component has it");
            if (children.GetValue(identity) == null) children.SetValue(identity, new List<NetworkIdentity>());
            return identity;
        }

        // The Ball's component that has an owner: the one made by the test game's RosterOwn
        protected static Chatter Owned()
        {
            foreach (var one in SceneObjects.All<Chatter>())
            {
                if (one.ball && one.isSpawned && one.owner.HasValue) return one;
            }
            return null;
        }

        [UnityTearDown]
        public IEnumerator Shelved()
        {
            if (shelf != null) Object.Destroy(shelf);
            shelf = null;
            yield return null;
        }

        // The game ended with the network, and what PurrNet cleans up after a stop is none of the match's
        protected IEnumerator Ended()
        {
            yield return Until(() => runner.waiting && !runner.running, 15, "the game to end once PurrNet stopped");
            for (var i = 0; i < 30; i++) yield return null; // PurrNet's cleanup runs in the frames after
            Assert.IsTrue(launcher != null, "PurrNet's cleanup after a stop left the match's object in its scene");
            Assert.IsTrue(chat != null && !chat.isSpawned, "its PurrNet component is spawned no more");
            Assert.AreEqual(0, riding.Identities);
        }
    }

    [Category("ManagerIdentitiesHost")]
    public class ManagerIdentitiesHostTests : ManagerIdentitiesFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator PurrNetsComponentsOnSimulatedObjectsAreSpawnedByHand()
        {
            var role = Role.Read("host");
            yield return Opened(role.port);
            Chatting();

            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0, 30, "the game to start as PurrNet's server started");
            yield return Until(() => Shown(launcher), 60, "the match to show the scene's Launcher");
            yield return Until(() => chat.isSpawned, 30, "the Launcher's PurrNet component to be spawned once the match shows it");
            Assert.IsTrue(chat.isManualSpawn, "spawned by the package, and not picked up by PurrNet as its scene's object");
            Assert.IsTrue(chat.id.HasValue);
            Assert.AreEqual(1, chat.spawnedAsServer);
            Assert.IsFalse(placed.isSpawned, "a NetworkTransform on an object of the match isn't spawned");
            Assert.AreEqual(1, riding.Identities);
            yield return Until(() => manager.isClient && chat.observers.Count == 1, 30, "the host's own player to observe it");
            role.Write($"room {role.port}");

            // The other editor's player observes it once it has it, under the id PurrNet reserved here
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            yield return Until(() => chat.observers.Count == 2, 60, "the client to have the Launcher's component and observe it");
            role.Write($"chat {chat.objectId.ToString(CultureInfo.InvariantCulture)}");
            chat.Shout("from the server");
            yield return Until(() => chat.whispered == "from the client", 60, "the client's RPC to reach the server's component");
            Assert.AreNotEqual(manager.localPlayer, chat.whisperer, "from the other editor's player");

            // A spawned object's: each Ball the client fires has one, for the under a second it lives. Three, one
            // after another: the pool hands the second Ball the first one's GameObject, spawned again under new ids
            yield return Until(() => Chatter.ballsWhispered >= 3, 120, "three Balls' components on the client to reach the server's");
            role.Write("balls");

            // An owned entity's: the Ball the client asked the match for is its player's, and so is the Ball's
            // PurrNet component, whose owner alone may call Claim
            Chatter theirs = null;
            yield return Until(() => (theirs = Owned()) != null && theirs.claimed == "mine", 120, "the client's owned Ball's component to be its player's here, and its owner's RPC to arrive");
            Assert.AreNotEqual(manager.localPlayer, theirs.owner.Value, "the other editor's player owns it, as it owns the Ball in the match");
            Assert.AreEqual(theirs.whisperer, theirs.owner.Value, "the PurrNet player that owns it is the one whose machine it was whispered from");

            // Who each player of the match is in PurrNet, as the match's world has it on this machine
            Assert.IsTrue(riding.PlayerOf(runner.status.player, out var me), "the match has what PurrNet calls the host's own player");
            Assert.AreEqual(manager.localPlayer, me);
            var others = 0;
            for (uint player = 1; player <= 16; player++)
            {
                if (player == runner.status.player || !riding.PlayerOf(player, out var who)) continue;
                others++;
                Assert.AreEqual(theirs.owner.Value, who, "the match's other player is the other editor's PurrNet player");
            }
            Assert.AreEqual(1, others);
            BothPresent(me);
            Assert.IsFalse(riding.PlayerOf(0, out _), "no player is nobody");

            // The same in game C#, whose PlayerID is PurrNet's: the match keeps a player's
            // place, and plain C# reads the PurrNet player of it and hands the match the place of one
            Assert.AreEqual(theirs.owner.Value, theirs.GetComponent<PurrEntity>().Get<PurrNet.Cheetah.Owner>().player,
                "the owned Ball's Owner.player, read in plain C#, is the PurrNet player that owns its component");
            var none = default(Identities.Seats);
            Identities.Seating.Take(ref none);
            Identities.Seating.Give(theirs.owner.Value, ref none);
            yield return Until(() => runner.Get<Identities.Seats>().takes == 1 && runner.Get<Identities.Seats>().given == theirs.owner.Value, 60,
                "the match to keep the sender of a command and the player a command was handed");
            Assert.AreEqual(manager.localPlayer, runner.Get<Identities.Seats>().taken, "a command's [Sender], kept in the match, reads as the host's own PurrNet player");
            Identities.Seating.Give(new PlayerID(4040, false), ref none);
            yield return Until(() => runner.Get<Identities.Seats>().given == default, 60, "a player the match hasn't to be kept as no player");
            Identities.Seating.Give(theirs.owner.Value, ref none);
            yield return Until(() => runner.Get<Identities.Seats>().given == theirs.owner.Value, 60, "the other editor's player to be kept again");
            role.Write($"players {manager.localPlayer.id.value.ToString(CultureInfo.InvariantCulture)} {theirs.owner.Value.id.value.ToString(CultureInfo.InvariantCulture)}");
            role.Write("owned");

            yield return Until(() => role.Peer("leaving") != null, 120, "the client to leave");
            yield return Until(() => chat.observers.Count == 1, 60, "the player that left to observe it no more");
            Assert.IsTrue(chat.isSpawned);

            manager.StopClient();
            manager.StopServer();
            yield return Ended();
            Assert.GreaterOrEqual(chat.despawnedAsServer, 1);
            role.Write("done");
        }
    }

    [Category("ManagerIdentitiesClient")]
    public class ManagerIdentitiesClientTests : ManagerIdentitiesFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator AClientHasThemUnderTheServersIds()
        {
            var role = Role.Read("client");
            yield return Opened(5000);
            Chatting();

            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to start PurrNet's server and say its port");
            loopback.serverPort = ushort.Parse(room, CultureInfo.InvariantCulture);
            manager.StartClient();
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, "the game to start in the server's match once PurrNet connected");
            Identities.Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the match to show the scene's Launcher");
            Assert.AreSame(launcher, gun.gameObject);

            yield return Until(() => chat.isSpawned && chat.spawnedAsClient == 1, 60, "the Launcher's PurrNet component to be spawned here as the server's is");
            Assert.IsTrue(chat.isManualSpawn, "spawned by the package, and not picked up by PurrNet as its scene's object");
            Assert.IsFalse(placed.isSpawned, "a NetworkTransform on an object of the match isn't spawned");
            string theirs = null;
            yield return Until(() => (theirs = role.Peer("chat")) != null, 60, "the host to say its component's id");
            Assert.AreEqual(theirs, chat.objectId.ToString(CultureInfo.InvariantCulture), "one id on both machines: the one PurrNet reserved on the server");

            yield return Until(() => chat.shouted == "from the server", 60, "the server's RPC to reach this machine's component");
            chat.Whisper("from the client");

            // Balls: one a second until the echoes of three whispers came back
            var next = 0f;
            yield return Until(() =>
            {
                if (Chatter.ballsEchoed >= 3) return true;
                if (Time.realtimeSinceStartup < next) return false;
                next = Time.realtimeSinceStartup + 1;
                gun.Fire(new Vector3(0, 0, 1));
                return false;
            }, 120, "three Balls' components to be spawned here, reach the server's and hear its answer, each in its Ball's lifetime");
            yield return Until(() => role.Peer("balls") != null, 60, "the host to have heard three Balls' whispers");

            // A Ball of this player's own: its PurrNet component is this player's too, from its first callback
            Assert.IsTrue(runner.SendCommand("RosterOwn", default(PurrEntityId), null), "the test game's command for a ball its sender owns");
            Chatter own = null;
            yield return Until(() => (own = Owned()) != null && own.spawnedAsClient >= 1, 60, "the owned Ball's component to be spawned here with an owner");
            Assert.IsTrue(own.isOwner, "this machine's player owns it, as it owns the Ball in the match");
            Assert.IsTrue(own.ownedAsSpawned, "OnSpawned saw the owner: it came with the ids");
            Assert.IsFalse(chat.owner.HasValue, "the Launcher is nobody's in the match, and its component nobody's in PurrNet");
            own.Claim("mine");
            yield return Until(() => role.Peer("owned") != null, 60, "the host to hear the owner's RPC");

            // Who each player of the match is in PurrNet: a client has it as the server does, from the match's world
            var ids = role.Peer("players").Split(' ');
            Assert.IsTrue(riding.PlayerOf(runner.status.player, out var me), "the match has what PurrNet calls this machine's player");
            Assert.AreEqual(manager.localPlayer, me);
            Assert.AreEqual(ids[1], me.id.value.ToString(CultureInfo.InvariantCulture), "the id the server has for this machine's player");
            var others = 0;
            for (uint player = 1; player <= 16; player++)
            {
                if (player == runner.status.player || !riding.PlayerOf(player, out var who)) continue;
                others++;
                Assert.AreEqual(ids[0], who.id.value.ToString(CultureInfo.InvariantCulture), "the match's other player is the host's own PurrNet player");
            }
            Assert.AreEqual(1, others);
            BothPresent(me);
            // In game C# too: what the host's commands kept in the match reads here as PurrNet's players (the last
            // of them as its tick comes: the host said so as its own world had it)
            yield return Until(() => runner.Get<Identities.Seats>().given == manager.localPlayer, 60,
                "the player the host's command was handed to read here as this machine's PurrNet player");
            var seats = runner.Get<Identities.Seats>();
            Assert.AreEqual(1, seats.takes, "the host's command is in this machine's world");
            Assert.AreEqual(ids[0], seats.taken.id.value.ToString(CultureInfo.InvariantCulture), "the sender the match kept is the host's own PurrNet player");
            Assert.AreEqual(manager.localPlayer, own.GetComponent<PurrEntity>().Get<PurrNet.Cheetah.Owner>().player, "this machine's own Ball's Owner.player is its PurrNet player");
            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 60, 120, "60 more ticks to be verified");
            Assert.AreEqual(0u, runner.status.resyncs, "no tick the server confirmed came out otherwise on this machine");

            role.Write("leaving");
            manager.StopClient();
            yield return Ended();
            Assert.GreaterOrEqual(chat.despawnedAsClient, 1);
            yield return Until(() => role.Peer("done") != null, 120, "the host to end");
            role.Write("done");
        }
    }
}
