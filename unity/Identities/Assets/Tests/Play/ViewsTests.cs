// The Views scene, played in Unity (Assets/Game/Views; the scene is Unity's own bytes, made by
// Assets/Editor/ViewsSetup.cs).
// What this machine shows is written apart from the simulation: a [View], plain C# Unity's
// runner calls every frame, which reads the match's state (the Knight's panel); an [On, Local], plain C# called once as
// this machine hears the event (the Knight's "Hit"), and one that hears an event of Purr's own (each Herald's
// PlayerJoined, through an [Embed] tap); a [View] that moves an object that only shows (the Crate's Model); and the
// inline `View(() => ...)`, as predicted and with `verified: true` (the Brawler's); and a [ViewCall] method, whose
// call from simulated code is such a View: on the Brawler, with [Verified], and a static one.
// Each test strikes by a command, as a click would, and waits on the clock.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Brawler = Views.Brawler;
using Crate = Views.Crate;
using Herald = Views.Herald;
using Knight = Views.Knight;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class ViewsTests
    {
        const string Scene = "Assets/Scenes/Views.unity";

        PurrRunner runner;
        Knight knight;
        Brawler brawler;
        Crate crate;
        Herald[] heralds;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            knight = Object.FindAnyObjectByType<Knight>();
            brawler = Object.FindAnyObjectByType<Brawler>();
            crate = Object.FindAnyObjectByType<Crate>();
            heralds = SceneObjects.All<Herald>();
            Assert.IsNotNull(knight, "the Views scene has the Knight");
            Assert.IsNotNull(brawler, "...the Brawler");
            Assert.IsNotNull(crate, "...the Crate");
            Assert.AreEqual(2, heralds.Length, "...and two Heralds");
            Assert.IsTrue(knight.gameOverPanel.activeSelf, "the scene saved the Knight's panel on");
            Assert.IsFalse(brawler.deathScreen.gameObject.activeSelf, "...and the Brawler's death screen off");
            // What the lines play is silence, to ears that hear nothing
            new GameObject("Ears").AddComponent<AudioListener>();
            AudioListener.volume = 0;
            var silence = AudioClip.Create("Silence", 44100, 1, 44100, false);
            knight.hitSound.clip = silence;
            brawler.hitSound.clip = silence;
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(knight.gameObject) && Shown(brawler.gameObject) && Shown(crate.gameObject), 30, "the match to show the Knight, the Brawler and the Crate");
            // ...and to have heard its start: the scene is the match's from its first tick (the editor's open scenes
            // are its opening), so the frame that first shows it can be the one whose end hears
            // this machine's PlayerJoined, which each Herald's [On, Local] counts. A test that counts the calls from
            // here counts its own.
            yield return Until(() => heralds[0].welcomed > 0 && heralds[1].welcomed > 0, 10, "each Herald to hear this machine's player join");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static IEnumerator Seconds(float seconds)
        {
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < seconds) yield return null;
        }

        // A strike of 3, and the match's hp after it
        static IEnumerator Struck(Func<int> hp, Action strike, string who)
        {
            var was = hp();
            strike();
            yield return Until(() => hp() == was - 3, 10, $"the {who}'s hp to fall by the strike");
        }

        [UnityTest]
        public IEnumerator AViewRunsEveryFrameFromTheMatchsState()
        {
            // [View] void Show() { gameOverPanel.SetActive(hp <= 0); }: the panel the scene saved on is off while the
            // Knight lives
            yield return Until(() => !knight.gameOverPanel.activeSelf, 10, "the Knight's [View] to turn its panel off");
            var viewed = PurrViews.Viewed;
            yield return null;
            yield return null;
            Assert.Greater(PurrViews.Viewed, viewed, "the [View] is called every frame");
            // Turned on by other code, it is off again the next frame: the view says what the state says, each frame
            knight.gameOverPanel.SetActive(true);
            yield return null;
            yield return null;
            Assert.IsFalse(knight.gameOverPanel.activeSelf, "the [View] turned the panel off again the next frame");
            // Struck to 1 the Knight lives; to -2 it doesn't, and its panel is on
            for (var i = 0; i < 3; i++) yield return Struck(() => knight.hp, () => knight.Strike(3), "Knight");
            yield return null;
            Assert.IsFalse(knight.gameOverPanel.activeSelf, "the Knight at 1 hp has its panel off");
            yield return Struck(() => knight.hp, () => knight.Strike(3), "Knight");
            yield return Until(() => knight.gameOverPanel.activeSelf, 10, "the Knight's [View] to turn its panel on at -2 hp");
        }

        [UnityTest]
        public IEnumerator AnOnLocalRunsOnceAsThisMachineHearsTheEvent()
        {
            Assert.IsFalse(knight.animator.GetBool("Hit"), "nothing was shown before the strike");
            // [On<Damage>, Local] void ShowHurt(Damage d) { animator.SetTrigger("Hit"); hitSound.Play(); }
            var heard = PurrViews.Heard;
            knight.Strike(3);
            yield return Until(() => knight.animator.GetBool("Hit"), 10, "the Knight's [On, Local] to set its Animator's trigger");
            Assert.AreEqual(7, knight.hp, "it ran with the tick that heard the event shown");
            Assert.AreEqual(heard + 1, PurrViews.Heard, "it was called once");
            // Once, whatever the ticks that follow do: the trigger, taken off, stays off
            knight.animator.ResetTrigger("Hit");
            yield return Seconds(1);
            Assert.IsFalse(knight.animator.GetBool("Hit"), "the [On, Local] ran once for the one strike");
            Assert.AreEqual(heard + 1, PurrViews.Heard, "...and was called once in all");
            // Another strike, another call
            knight.Strike(3);
            yield return Until(() => knight.animator.GetBool("Hit"), 10, "the Knight's [On, Local] to hear the second strike");
            Assert.AreEqual(4, knight.hp);
        }

        [UnityTest]
        public IEnumerator AViewLambdaRunsAsPredictedAndOnceConfirmed()
        {
            // View(() => { animator.SetTrigger("Hit"); hitSound.Play(); }) in the Brawler's [On] Hurt
            brawler.Strike(3);
            yield return Until(() => brawler.animator.GetBool("Hit"), 10, "the Brawler's View to set its Animator's trigger");
            Assert.AreEqual(0, brawler.deathScreen.opened, "the verified View is only for a Brawler at 0 hp or under");
            for (var i = 0; i < 2; i++) yield return Struck(() => brawler.hp, () => brawler.Strike(3), "Brawler");
            Assert.AreEqual(0, brawler.deathScreen.opened);
            // if (hp <= 0) View(verified: true, () => deathScreen.Open())
            yield return Struck(() => brawler.hp, () => brawler.Strike(3), "Brawler");
            yield return Until(() => brawler.deathScreen.opened > 0, 10, "the Brawler's verified View to open its death screen once the server confirmed the tick");
            Assert.IsTrue(brawler.deathScreen.gameObject.activeSelf, "deathScreen.Open() ran against Unity's GameObject");
            yield return Seconds(1);
            Assert.AreEqual(1, brawler.deathScreen.opened, "the verified View ran once");
        }

        [UnityTest]
        public IEnumerator AViewCallRunsOnItsObjectAndAStaticOneWithNone()
        {
            // (The counts are statics, which a Play with no domain reload keeps: each is read from where it stood)
            int flinches = Views.Ringside.flinches, bells = Views.Ringside.bells, falls = Views.Ringside.falls;
            // Flinch(d.amount, d.amount > 2 ? Blow.Heavy : Blow.Light) in the Brawler's [On] Hurt: this machine's
            // plain C#, run on the Brawler's own object, handed what the call was at the line
            brawler.Strike(3);
            yield return Until(() => Views.Ringside.flinches > flinches, 10, "the Brawler's [ViewCall] to run on this machine");
            Assert.AreEqual(3, Views.Ringside.flinched, "it is handed the amount the call had");
            Assert.AreEqual(Views.Blow.Heavy, Views.Ringside.blow, "...and the enum");
            Assert.AreSame(brawler, Views.Ringside.last, "...and runs on the object that shows the entity");
            Assert.AreEqual("struck for 3", Views.Ringside.words, "...and text, as the line had it");
            Assert.AreEqual("struck for 3", Views.Ringside.cried, "a View's lambda is handed text too");
            // Ringside.Bell(hp): a static one, which no object plays
            yield return Until(() => Views.Ringside.bells > bells, 10, "the static [ViewCall] to run on this machine");
            Assert.AreEqual(7, Views.Ringside.rung, "it is handed the hp as it was at the line");
            Assert.AreEqual("hp 7", Views.Ringside.said, "...and its text");
            yield return Seconds(1);
            Assert.AreEqual(flinches + 1, Views.Ringside.flinches, "a call plays once, whatever the rollbacks");
            Assert.AreEqual(bells + 1, Views.Ringside.bells, "...the static one too");
            Assert.AreEqual(falls, Views.Ringside.falls, "the [ViewCall, Verified] is only called for a Brawler at 0 hp or under");
            // A lighter blow: the values are each call's own
            brawler.Strike(2);
            yield return Until(() => Views.Ringside.flinches > flinches + 1, 10, "the second call to run");
            Assert.AreEqual(2, Views.Ringside.flinched);
            Assert.AreEqual(Views.Blow.Light, Views.Ringside.blow);
            Assert.AreEqual("struck for 2", Views.Ringside.words);
            yield return Until(() => Views.Ringside.bells > bells + 1, 10, "the second static call to run");
            Assert.AreEqual("ding", Views.Ringside.said, "a text left out of the call is its parameter's default");
            // if (hp <= 0) Fall(), a [ViewCall, Verified]: only once the server confirmed the tick. The match knows that one
            // waits for it, and keeps such for a machine that falls far behind
            Assert.AreEqual(1, runner.verifiedSaid);
            brawler.Strike(5);
            yield return Until(() => Views.Ringside.falls > falls, 10, "the [ViewCall, Verified] to run once the server confirmed the tick");
            yield return Seconds(1);
            Assert.AreEqual(falls + 1, Views.Ringside.falls, "...once");
        }

        // What a tick says to an object whose Unity scene is still loading is heard once that object is there, each
        // once and in the order it was sent, with its text: the Views scene is unloaded
        // by hand, the match strikes the Brawler and the Knight as nothing shows them, and the runner loads it again
        [UnityTest]
        public IEnumerator WhatsSaidWhileASceneLoadsIsHeardOnceItIsThere()
        {
            PurrEntityId toBrawler = brawler.GetComponent<PurrEntity>().entity.id, toKnight = knight.GetComponent<PurrEntity>().entity.id;
            int flinches = Views.Ringside.flinches, bells = Views.Ringside.bells, world = 0;
            void Hurt(Views.Damage _) => world++;
            var views = brawler.gameObject.scene;
            SceneManager.SetActiveScene(SceneManager.CreateScene("Elsewhere"));
            new GameObject("Ears").AddComponent<AudioListener>();
            runner.LoadsScenes = false;
            yield return SceneManager.UnloadSceneAsync(views);
            Assert.IsTrue(brawler == null && knight == null, "nothing shows the Brawler and the Knight");
            PurrNet.Cheetah.PurrEvents.Subscribe<Views.Damage>(Hurt);
            try
            {
                Assert.IsTrue(runner.SendCommand("Views.Brawler_Strike", toBrawler, new object[] { 3 }));
                yield return Until(() => Views.Ringside.bells > bells, 10, "the static [ViewCall] of the first strike, which no object plays");
                Assert.IsTrue(runner.SendCommand("Views.Brawler_Strike", toBrawler, new object[] { 2 }));
                Assert.IsTrue(runner.SendCommand("Views.Knight_Strike", toKnight, new object[] { 4 }));
                yield return Until(() => world == 3 && Views.Ringside.bells == bells + 2, 10, "the match's three strikes, which a listener of the whole match hears");
                yield return Seconds(0.5f);
                Assert.AreEqual(flinches, Views.Ringside.flinches, "nothing is there to flinch");

                runner.LoadsScenes = true;
                yield return Until(() => (brawler = Object.FindAnyObjectByType<Brawler>()) != null && Shown(brawler.gameObject), 30, "the scene again");
                knight = Object.FindAnyObjectByType<Knight>();
                yield return Until(() => Views.Ringside.flinches >= flinches + 2 && knight.animator.GetBool("Hit"), 10, "what was said to the two of them");
                Assert.AreEqual("struck for 2", Views.Ringside.words, "the last of the two strikes, with its text");
                Assert.AreSame(brawler, Views.Ringside.last);
                Assert.AreEqual(5, brawler.hp);
                Assert.AreEqual(6, knight.hp);
                yield return Seconds(0.5f);
                Assert.AreEqual(flinches + 2, Views.Ringside.flinches, "each is heard once");
                Assert.AreEqual(3, world, "a listener of the whole match hears nothing twice");
                Assert.AreEqual(bells + 2, Views.Ringside.bells, "...nor does a static [ViewCall]");
            }
            finally
            {
                PurrNet.Cheetah.PurrEvents.Unsubscribe<Views.Damage>(Hurt);
            }
        }

        [UnityTest]
        public IEnumerator AViewMovesAnObjectThatOnlyShows()
        {
            // The Model, a child with nothing on it that only plain C# names, is no entity: the runner never places it
            Assert.IsFalse(crate.model.TryGetComponent<PurrEntity>(out _), "the Crate's Model is no entity of the match");
            Assert.AreEqual(crate.transform, crate.model.parent, "...and is under the Crate");
            var at = crate.transform.localPosition;
            // [On<Damage>, Local] void ShowKnock(Damage d) => shake = 0.5f;
            // [View] void Show() { ...; model.localPosition = new Vector3(Mathf.Sin(Time.time * 60) * shake * 0.1f, 0, 0); }
            crate.Knock(1);
            yield return Until(() => crate.knocks == 1, 10, "the match to hear the knock");
            yield return Until(() => Mathf.Abs(crate.model.localPosition.x) > 0, 10, "the Crate's [View] to shake its Model");
            Assert.AreEqual(at, crate.transform.localPosition, "the Crate stayed where the match has it");
            // The shake dies away, and the Model is back where the scene has it
            yield return Until(() => crate.shake == 0 && crate.model.localPosition == Vector3.zero, 10, "the shake to end");
            Assert.AreEqual(at, crate.transform.localPosition, "...and the Crate stayed put all along");
        }

        [UnityTest]
        public IEnumerator AViewPassKeepsEventBytesOnlyWhileThereAreEvents()
        {
            // The Crate runs a native pass between plain views. Inspect the original hearing
            // after that pass, while the runner still has both packets in hand.
            bool copied = false, cleared = false;
            void Observe(PurrRunner current)
            {
                if (current != runner) return;
                var heard = current.HeardPacket;
                if (ReferenceEquals(heard, current.packet)) return;
                if (heard.HeardCount > 0 && heard.Size > 0) copied = true;
                if (copied && heard.HeardCount == 0 && heard.Size == 0 && current.packet.Size > 0) cleared = true;
            }
            PurrRunner.AfterViews += Observe;
            try
            {
                knight.Strike(3);
                yield return Until(() => copied, 10, "a view pass to preserve the strike's event packet");
                yield return Until(() => cleared, 10, "the next quiet frame to keep an empty hearing without packet bytes");
                Assert.AreEqual(7, knight.hp);
            }
            finally
            {
                PurrRunner.AfterViews -= Observe;
            }
        }

        [UnityTest]
        public IEnumerator NativeAndPlainViewsAlternateInAFrame()
        {
            // [View] void RelayAsk() => relayAsked++;                                     plain pass 0
            // [View, Native, After(nameof(RelayAsk))] void RelayPlan() => relayPlanned = relayAsked * 10;   native pass 1
            // [View, After(nameof(RelayPlan))] void RelayShow() => relayShown = relayPlanned;   plain pass 1
            yield return Until(() => crate.relayAsked > 2, 10, "the Crate's first plain view to run a few frames");
            for (var frame = 0; frame < 30; frame++)
            {
                Assert.Greater(crate.relayAsked, 0, "the plain view before the native pass runs");
                Assert.AreEqual(crate.relayAsked * 10, crate.relayPlanned, "the native pass read what the plain view wrote this frame");
                Assert.AreEqual(crate.relayPlanned, crate.relayShown, "...and the plain view after it read its answer, the same frame");
                var asked = crate.relayAsked;
                yield return null;
                Assert.GreaterOrEqual(crate.relayAsked, asked, "...counting on, frame after frame");
            }
        }

        [UnityTest]
        public IEnumerator APlainViewReadsWhatTheServerConfirmed()
        {
            // [View] void Ticks(in Time time, [Verified] in Time confirmed): the frame's tick and the confirmed one
            yield return Until(() => crate.tickConfirmed > 2, 10, "the Crate's view to be handed a confirmed tick");
            var first = crate.tickConfirmed;
            for (var frame = 0; frame < 30; frame++)
            {
                Assert.LessOrEqual(crate.tickConfirmed, crate.tickPredicted, "the confirmed tick is never ahead of the predicted one");
                var confirmed = crate.tickConfirmed;
                yield return null;
                Assert.GreaterOrEqual(crate.tickConfirmed, confirmed, "...and goes on, frame after frame");
            }
            yield return Until(() => crate.tickConfirmed > first, 10, "the confirmed tick to move on");
        }

        [UnityTest]
        public IEnumerator JoinedPlayerOwnsFromMatchArrays()
        {
            foreach (var herald in heralds)
            {
                yield return Until(() => herald.claimSeen, 10, "the match to read the claimed bool slot");
                yield return Until(() => herald.playerSeen, 10, "the match to read the joined PlayerID slot");
                yield return Until(() => herald.isOwner, 10, "the joined player to own the Herald");
            }
        }

        [UnityTest]
        public IEnumerator AnOnLocalHearsAnEventOfPurrsOwn()
        {
            // [On<Events.PlayerJoined>, Local] void Welcome(PlayerJoined e) => welcomed++;, on each Herald: the event is sent to the world
            // [On<Events.Spawned>, Local] and [Verified] on each Herald: per-entity Spawned for a scene opened via OpenScene
            yield return Until(() => heralds[0].welcomed > 0 && heralds[1].welcomed > 0
                && heralds[0].localSpawned > 0 && heralds[1].localSpawned > 0
                && heralds[0].verifiedSpawned > 0 && heralds[1].verifiedSpawned > 0, 10,
                "each Herald's [On, Local] to hear PlayerJoined and its own Spawned (predicted and verified)");
            yield return Seconds(1);
            foreach (var herald in heralds)
            {
                Assert.AreEqual(1, herald.welcomed, $"{herald.name} heard the one player that joined, once");
                Assert.AreEqual(1, herald.localSpawned, $"{herald.name} heard its own local Spawned once");
                Assert.AreEqual(1, herald.verifiedSpawned, $"{herald.name} heard its own verified local Spawned once");
            }
        }
    }
}
#endif
