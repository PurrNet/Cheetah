// The component marks in Play, the match's fields read and written, and what an Inspector shows and changes of an
// object's own fields.
// The match's field goes in through the machine that runs it and the match goes on from it, at the latest tick or at
// one time travel shows; a [Local] field is written at once. The drawing itself isn't run: batch mode draws no window.
//
// An EditMode test, because the inspector is the editor's: Play is entered as its button enters it.

using System;
using System.Collections;
using System.Linq;
using System.Reflection;
using Identities;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

namespace Identities.EditorTests
{
    public class InspectTests
    {
        const string Scene = "Assets/Scenes/Arena.unity";

        static IEnumerator Until(Func<bool> done, double seconds, string what)
        {
            var started = EditorApplication.timeSinceStartup;
            while (!done())
            {
                if (EditorApplication.timeSinceStartup - started > seconds) Assert.Fail($"waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static IEnumerator Frames(int count)
        {
            for (var i = 0; i < count; i++) yield return null;
        }

        // An array the match keeps, as the Inspector reads it off the component (what PurrInspected.Fill writes): a
        // plain read of one is said by PCS0601, since plain C# isn't shown the match's arrays
        static T[] Held<T>(Market market, string field) => (T[])typeof(Market).GetField(field).GetValue(market);

        // The field `field` of the component named `component` of the entity `shown` shows, as the inspector reads it
        static PurrValue Field(GameObject shown, string component, string field, out int type, out uint offset, bool local = false)
        {
            type = -1;
            offset = 0;
            var now = PurrInspection.Now();
            Assert.IsNotNull(now, "the inspector reads the match");
            var place = now.PlaceOf(now.runner.EntityOf(shown));
            Assert.GreaterOrEqual(place, 0, $"the inspected packet has {shown.name}'s entity");
            foreach (var part in now.entities[place])
            {
                if (now.Name(part.type) != component) continue;
                var t = local ? part.local : part.type;
                Assert.GreaterOrEqual(t, 0, $"{component} has local fields");
                var f = now.schema.types[t].Field(field);
                Assert.IsNotNull(f, $"{now.schema.types[t].name} has {field}");
                type = t;
                offset = f.offset;
                var v = now.Read(part, local, f);
                Assert.IsNotNull(v, $"{component} has its {(local ? "local fields" : "value")} in the packet");
                return v;
            }
            Assert.Fail($"{shown.name}'s entity has {component}: it has {string.Join(", ", now.entities[place].Select(p => now.Name(p.type)))}");
            return null;
        }

        static int Int(PurrValue v) => BitConverter.ToInt32(v.bytes, 0);

        [UnityTest]
        public IEnumerator AFieldChangedInWorldIsTheMatchsFromThatTick()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start(); // The scene has no runner of its own, and the one made for it starts no match by itself
            try
            {
                GameObject patient = null, scout = null;
                yield return Until(() =>
                {
                    patient = GameObject.Find("Patient");
                    var s = Object.FindAnyObjectByType<Scout>();
                    scout = s != null ? s.gameObject : null;
                    var runner = PurrRunner.current;
                    return runner != null && runner.running && patient != null && scout != null && !runner.EntityOf(patient).IsNull && !runner.EntityOf(scout).IsNull;
                }, 60, "the match to show the Patient and the Scout");
                var runner = PurrRunner.current;
                var id = runner.EntityOf(patient);
                var hint = PurrObjectHintsGUI.Made(patient);
                Assert.AreEqual(PurrHintWord.Simulated, PurrObjectHintsGUI.Badge(hint, patient.GetComponent<Health>()).word);
                Assert.IsNull(PurrObjectHintsGUI.Badge(hint, scout.GetComponent<Scout>()), "a different object's header");

                // The Patient is poisoned in the Arena: cured, its Health recovers a point a tick
                patient.GetComponent<Health>().Cure();
                yield return Until(() => patient.GetComponent<Poisoned>() == null, 10, "the Patient's Poisoned to be gone");

                // The runner's foldouts: this machine's player, who owns the Patient it dosed, and the match's numbers
                patient.GetComponent<Health>().Dose(new System.Collections.Generic.List<int> { 1 });
                var details = new PurrStatusGUI.Details();
                yield return Until(() =>
                {
                    details.ReadPlayers(runner);
                    return details.players.Count == 1 && details.players[0].objects.Contains(patient);
                }, 10, "the runner's Inspector to list this machine's player with the Patient");
                Assert.AreEqual("Player 1 (this machine)", details.players[0].name);
                Assert.IsNull(details.players[0].purrNet, "PurrNet carries no match here");
                Assert.AreEqual("Player 1 (this machine)", PurrInspected.Owner(patient));
                Assert.AreEqual(id.ToString(), PurrInspected.Id(patient));
                details.ReadNumbers(runner);
                Assert.Greater(int.Parse(details.numbers.Single(n => n.label.text == "Tick").value), 0);
                Assert.GreaterOrEqual(int.Parse(details.numbers.Single(n => n.label.text == "Simulated Objects").value), 2);
                Assert.IsFalse(details.numbers.Any(n => n.label.text == "Ping"), "a match played alone has no ping");
                Assert.AreEqual(0, runner.ping);

                // Read, paused: the Patient's Health as the match has it, which is what plain C# reads
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);
                Assert.AreEqual(patient.GetComponent<Health>().value, Int(Field(patient, "Health", "value", out var health, out var valueAt)),
                    "the inspector reads the Patient's Health as plain C# does");

                // Paused at the latest tick, a value written is the match's from there
                var v = Field(patient, "Health", "value", out _, out _);
                BitConverter.GetBytes(40).CopyTo(v.bytes, 0);
                Assert.IsTrue(runner.SetMatchField(health, valueAt, id, v.Write()), "the machine that runs the match takes the change");
                Assert.AreEqual(PurrTravelState.Paused, runner.travel.state, "a paused match stays paused");
                yield return Frames(2);
                Assert.AreEqual(40, Int(Field(patient, "Health", "value", out _, out _)), "the tick shown has the value written");
                Assert.IsTrue(runner.Step(), "the match steps a tick on");
                yield return Until(() => Int(Field(patient, "Health", "value", out _, out _)) == 41, 10, "the Health written to recover a point in the next tick");

                // At a tick shown again, the match goes back to it with the change, the ticks after it gone
                Assert.IsTrue(runner.Resume(), "the match goes on");
                yield return Until(() => runner.travel.last > runner.travel.first + 20, 20, "twenty ticks kept");
                Assert.IsTrue(runner.Pause(), "the match pauses again");
                var back = runner.travel.last - 10;
                Assert.IsTrue(runner.ShowTick(back), $"tick {back} shows again");
                yield return Frames(2);
                v = Field(patient, "Health", "value", out _, out _);
                BitConverter.GetBytes(7).CopyTo(v.bytes, 0);
                Assert.IsTrue(runner.SetMatchField(health, valueAt, id, v.Write()), "a tick shown again takes a change");
                Assert.AreEqual(back, runner.travel.last, "the ticks after the one changed are gone");
                Assert.AreEqual(back, runner.travel.shown, "...and it is the tick shown");
                yield return Frames(2);
                Assert.AreEqual(7, Int(Field(patient, "Health", "value", out _, out _)), "the tick shown has the value written");
                Assert.IsTrue(runner.Resume(), "the match goes on from the change");
                yield return Until(() => patient.GetComponent<Health>().value > 7 && patient.GetComponent<Health>().value < 60, 10,
                    "the Patient's Health to recover from 7, as plain C# reads it");

                // A list: the Scout's counts, given three elements
                var counts = Field(scout, "Scout", "counts", out var scoutType, out var countsAt);
                counts.items.Clear();
                foreach (var n in new[] { 3, 1, 4 })
                {
                    var item = PurrValue.Zero(PurrInspection.Now().types, counts.type.element);
                    BitConverter.GetBytes(n).CopyTo(item.bytes, 0);
                    counts.items.Add(item);
                }
                Assert.IsTrue(runner.SetMatchField(scoutType, countsAt, runner.EntityOf(scout), counts.Write()), "the match takes a list");
                yield return Until(() => scout.GetComponent<Scout>().counts.SequenceEqual(new[] { 3, 1, 4 }), 10, "the Scout's counts to be 3, 1, 4 as plain C# reads them");

                // A [Local] field: this machine's, written at once. The Scout's view counts the seconds it runs in
                // shownFor, which plain C# reads: given a thousand, it counts on from there
                var shownFor = Field(scout, "Scout", "shownFor", out var localType, out var shownAt, true);
                BitConverter.GetBytes(1000f).CopyTo(shownFor.bytes, 0);
                var scoutId = runner.EntityOf(scout);
                Assert.IsTrue(runner.SetLocalField(localType, shownAt, scoutId.birth, scoutId.lineage, shownFor.Write()), "a [Local] field is written");
                yield return Until(() => scout.GetComponent<Scout>().shownFor >= 1000f, 10, "the Scout's [Local] shownFor to count on from 1000 as plain C# reads it");

                // Every entity is there with its components
                var now = PurrInspection.Now();
                Assert.Greater(now.packet.EntityCount, 3, "the inspected packet has the scene's entities");
                Assert.IsTrue(now.entities.Take(now.packet.EntityCount).Any(e => e.Any(p => now.Name(p.type) == "Health")), "some entity has a Health");
            }
            finally
            {
                if (PurrRunner.current != null) PurrRunner.current.Resume();
            }
            yield return new ExitPlayMode();
        }

        // Each component's mark on an object's title bars, the runner's own PurrEntity aside, which Play alone adds
        static string Marks(GameObject go)
        {
            PurrObjectHints.Load(60);
            var hint = PurrObjectHintsGUI.Made(go);
            return string.Join(", ", go.GetComponents<Component>().Where(c => !(c is PurrEntity)).Select(c => $"{c.GetType().Name} {PurrObjectHintsGUI.Badge(hint, c)?.word.ToString() ?? "none"}"));
        }

        static void Change(PurrRunner runner, GameObject shown, string component, string field, Action<PurrValue> change)
        {
            var v = Field(shown, component, field, out var type, out var offset);
            change(v);
            Assert.IsTrue(runner.SetMatchField(type, offset, runner.EntityOf(shown), v.Write()), $"the match takes {component}.{field}");
        }

        static PurrValue Number(int n)
        {
            var types = PurrInspection.Now().types;
            var v = PurrValue.Zero(types, types.At(Array.FindIndex(types.schema.shapes, shape => shape.kind == "int" && shape.dim == 1)));
            BitConverter.GetBytes(n).CopyTo(v.bytes, 0);
            return v;
        }

        // An object an Inspector shows has the match's value in every field, whether plain C# reads it or not: a number,
        // an array, a list of text, rows of the game's own class with a prefab in them. Read as the Inspector reads
        // them, through a SerializedObject. Its marks are the same before, in and after Play.
        [UnityTest]
        public IEnumerator AnInspectedObjectShowsTheMatchsValues()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Market.unity", OpenSceneMode.Single);
            var marks = Marks(Object.FindAnyObjectByType<Market>().gameObject);
            StringAssert.Contains("Market Simulated", marks);
            SessionState.SetString("InspectTests.Marks", marks); // Entering Play loads the scripts again
            yield return new EnterPlayMode();
            Session.Start();
            marks = SessionState.GetString("InspectTests.Marks", "");
            {
                // Its own scope: what a lambda holds of one open before Play goes as the scripts load again
                GameObject market = null;
                Assert.AreEqual(marks, Marks(Object.FindAnyObjectByType<Market>().gameObject), "the marks as Play starts");
                yield return Until(() =>
                {
                    var m = Object.FindAnyObjectByType<Market>();
                    market = m != null ? m.gameObject : null;
                    var r = PurrRunner.current;
                    return r != null && r.running && market != null && !r.EntityOf(market).IsNull && m.made == 3;
                }, 60, "the match to show the Market, which has made its stalls");
                var runner = PurrRunner.current;
                Assert.AreEqual(marks, Marks(market), "the marks while the match plays");
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);

                // Before any change: a field plain C# reads (MarketTests, the offers) has the match's in each frame
                var component = market.GetComponent<Market>();
                var prefabs = Held<Offer>(component, "offers").Select(o => o.prefab).ToArray();
                var placed = Held<Stall>(component, "placed").ToArray();

                Change(runner, market, "Market", "prices", v => v.items.Add(Number(13)));
                Change(runner, market, "Market", "hidden", v => v.items.Clear());
                Change(runner, market, "Market", "signs", v => v.items[1].text = "south");
                Change(runner, market, "Market", "offers", v =>
                {
                    BitConverter.GetBytes(99).CopyTo(v.items[0].fields.Single(f => f.field.name == "cost").value.bytes, 0);
                    v.items[0].fields.Single(f => f.field.name == "sizes").value.items.Add(Number(21));
                    // The rows the other way round: each brings its own prefab with it
                    v.items.Reverse();
                });
                Change(runner, market, "Market", "placed", v => v.items.Reverse());
                yield return Frames(2);

                var made = component.made;
                component.made = -5; // What the object holds by itself: the frame's pass stores it again only as the match changes
                var serialized = new SerializedObject(component);
                SerializedProperty Of(string path)
                {
                    var p = serialized.FindProperty(path);
                    Assert.IsNotNull(p, $"Unity saves {path}");
                    return p;
                }
                Assert.AreEqual(3, Of("prices").arraySize, "an object no Inspector shows isn't written");
                Assert.AreEqual(2, prefabs.Distinct().Count(prefab => prefab != null), "the two rows have a prefab each");

                PurrInspected.Fill(market);
                serialized.Update();
                Assert.AreEqual(made, Of("made").intValue, "a number");
                Assert.AreEqual(new[] { 3, 5, 8, 13 }, Enumerable.Range(0, Of("prices").arraySize).Select(i => Of($"prices.Array.data[{i}]").intValue).ToArray(), "an array grown in the match");
                Assert.AreEqual(0, Of("hidden").arraySize, "a private array emptied in the match");
                Assert.AreEqual("south", Of("signs.Array.data[1]").stringValue, "a text in an array");
                Assert.AreEqual(99, Of("offers.Array.data[1].cost").intValue, "a number of a row of the game's own class");
                Assert.AreEqual(21, Of($"offers.Array.data[1].sizes.Array.data[{Of("offers.Array.data[1].sizes").arraySize - 1}]").intValue, "an array in a row");
                Assert.AreSame(prefabs[0], Of("offers.Array.data[1].prefab").objectReferenceValue, "a prefab in a row");
                Assert.AreSame(prefabs[1], Of("offers.Array.data[0].prefab").objectReferenceValue, "...and the other's");
                Assert.AreEqual(component.stallPrefabs.Length, Of("stallPrefabs").arraySize);
                Assert.IsTrue(component.stallPrefabs.All(EditorUtility.IsPersistent), "an array of prefabs has the project's own");
                Assert.AreEqual(placed.Reverse().ToArray(), Held<Stall>(component, "placed"), "an array of the scene's objects");

                // A look again makes nothing new where nothing changed: what an Inspector has open stays
                var rows = Held<Offer>(component, "offers");
                var row = rows[0];
                PurrInspected.Fill(market);
                Assert.AreSame(rows, Held<Offer>(component, "offers"));
                Assert.AreSame(row, Held<Offer>(component, "offers")[0]);

                runner.Resume();
            }
            yield return new ExitPlayMode();
            Assert.AreEqual(SessionState.GetString("InspectTests.Marks", ""), Marks(Object.FindAnyObjectByType<Market>().gameObject), "the marks after Play");
        }

        // A value changed in the Inspector, through a SerializedObject as its fields are, is the match's: what each field
        // held before is read back from the match itself. Where the match can't be changed, the component is greyed.
        [UnityTest]
        public IEnumerator AValueChangedInTheInspectorIsTheMatchs()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Market.unity", OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start();
            {
                Market market = null;
                yield return Until(() =>
                {
                    market = Object.FindAnyObjectByType<Market>();
                    var r = PurrRunner.current;
                    return r != null && r.running && market != null && !r.EntityOf(market.gameObject).IsNull && market.made == 3;
                }, 60, "the match to show the Market, which has made its stalls");
                var runner = PurrRunner.current;
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);
                PurrInspected.Fill(market.gameObject);
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.None, market.hideFlags, "this machine runs the match");
                Assert.IsNull(PurrInspected.Fixed(market.gameObject), "nothing keeps its values from being changed");
                var serialized = new SerializedObject(market);
                SerializedProperty Of(string path)
                {
                    var p = serialized.FindProperty(path);
                    Assert.IsNotNull(p, $"Unity saves {path}");
                    return p;
                }
                // (The arrays through Unity's own saving of them: plain C# reading the Market's is said by PCS0601)
                var first = Of("offers.Array.data[0].prefab").objectReferenceValue;
                var second = Of("offers.Array.data[1].prefab").objectReferenceValue;
                Assert.AreNotSame(first, second);
                var lone = Of("placed.Array.data[0]").objectReferenceValue;
                var heaviest = market.heaviest;

                Of("made").intValue = 8;
                Of("heaviest").floatValue = heaviest + 0.25f;
                Of("prices").arraySize = 4;
                Of("prices.Array.data[3]").intValue = 13;
                Of("signs.Array.data[1]").stringValue = "south";
                Of("offers.Array.data[0].cost").intValue = 99;
                Of("offers.Array.data[0].prefab").objectReferenceValue = second;
                Of("offers.Array.data[1].sizes.Array.data[0]").intValue = 21;
                Of("placed.Array.data[0]").objectReferenceValue = null;
                Assert.IsTrue(serialized.ApplyModifiedProperties());
                Undo.FlushUndoRecordObjects();

                // ...and changed again in the same frame, as a drag does
                Of("prices.Array.data[0]").intValue = 4;
                serialized.ApplyModifiedProperties();
                Undo.FlushUndoRecordObjects();
                yield return Frames(2);

                int[] Numbers(PurrValue v) => v.items.Select(Int).ToArray();
                PurrValue In(PurrValue row, string field) => row.fields.Single(f => f.field.name == field).value;
                var go = market.gameObject;
                Assert.AreEqual(8, Int(Field(go, "Market", "made", out _, out _)));
                Assert.AreEqual(heaviest + 0.25f, BitConverter.ToSingle(Field(go, "Market", "heaviest", out _, out _).bytes, 0));
                Assert.AreEqual(new[] { 4, 5, 8, 13 }, Numbers(Field(go, "Market", "prices", out _, out _)));
                Assert.AreEqual("south", Field(go, "Market", "signs", out _, out _).items[1].text);
                var offers = Field(go, "Market", "offers", out _, out _).items;
                Assert.AreEqual(99, Int(In(offers[0], "cost")));
                Assert.AreEqual(21, Int(In(offers[1], "sizes").items[0]));
                Assert.IsTrue(In(offers[0], "prefab").Same(In(offers[1], "prefab")), "a prefab dropped on a row");
                Assert.IsTrue(Field(go, "Market", "placed", out _, out _).items[0].bytes.All(b => b == 0), "a reference emptied");

                // ...and an object of the scene dropped on it again; the frames after show what was written
                yield return Frames(2);
                PurrInspected.Fill(go);
                serialized.Update();
                Assert.AreEqual(8, Of("made").intValue);
                Assert.AreSame(second, Of("offers.Array.data[0].prefab").objectReferenceValue);
                Of("placed.Array.data[0]").objectReferenceValue = lone;
                serialized.ApplyModifiedProperties();
                Undo.FlushUndoRecordObjects();
                yield return Frames(2);
                PurrInspected.Fill(go);
                serialized.Update();
                Assert.AreSame(lone, Of("placed.Array.data[0]").objectReferenceValue);

                // What can't be in the match is said, and the match's is shown again
                serialized.Update();
                Of("placed.Array.data[0]").objectReferenceValue = second;
                LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex("Market.placed of .* wasn't changed in the match: .* isn't an object of the match"));
                serialized.ApplyModifiedProperties();
                Undo.FlushUndoRecordObjects();
                yield return Frames(2);
                PurrInspected.Fill(go);
                serialized.Update();
                Assert.AreSame(lone, Of("placed.Array.data[0]").objectReferenceValue);

                // A recording's ticks are as they were played: greyed while it shows, and no longer than it is looked at
                var file = System.IO.Path.Combine(Application.temporaryCachePath, "inspect.purrrec");
                Assert.IsTrue(runner.SaveRecording(file), "the match so far is saved");
                Assert.IsTrue(runner.ReplayFile(file), "...and shows");
                yield return Until(() =>
                {
                    market = Object.FindAnyObjectByType<Market>();
                    return runner.travel.state == PurrTravelState.Replay && market != null && !runner.EntityOf(market.gameObject).IsNull;
                }, 20, "the recording to show the Market");
                PurrInspected.Fill(market.gameObject);
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.NotEditable, market.hideFlags, "a recording can't be changed");
                StringAssert.StartsWith("a recording is showing", PurrInspected.Fixed(market.gameObject), "...which is said under its name");
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.None, market.hideFlags, "no Inspector shows it now");
            }
            yield return new ExitPlayMode();
        }

        // A [Local] field plain C# keeps for itself is the object's own: looking at the object doesn't write over it
        [UnityTest]
        public IEnumerator AnInspectedObjectKeepsWhatPlainCodeKeepsInIt()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start();
            {
                // Its own scope: what a lambda holds of one open before Play goes as the scripts load again
                Scout scout = null;
                yield return Until(() =>
                {
                    scout = Object.FindAnyObjectByType<Scout>();
                    var r = PurrRunner.current;
                    return r != null && r.running && scout != null && !r.EntityOf(scout.gameObject).IsNull && scout.watched != null && scout.known.Count == 1;
                }, 60, "the match to show the Scout, which has seen the launcher");
                Assert.IsTrue(PurrRunner.current.Pause(), "the match pauses");
                yield return Frames(2);
                var watched = scout.watched;
                var known = scout.known;
                scout.mine = 77;
                scout.watched = null;
                PurrInspected.Fill(scout.gameObject);
                Assert.AreEqual(77, scout.mine, "a [Local] field nothing simulated touches");
                Assert.AreSame(watched, scout.watched, "a reference to another entity");
                Assert.AreSame(known, scout.known, "a list is filled where it is");

                // Changed in the Inspector: plain C#'s own stays on the object, one the simulation reads is sent to it
                var serialized = new SerializedObject(scout);
                serialized.FindProperty("mine").intValue = 78;
                serialized.FindProperty("shownFor").floatValue = 1000;
                serialized.ApplyModifiedProperties();
                Undo.FlushUndoRecordObjects();
                PurrInspected.Fill(scout.gameObject);
                Assert.AreEqual(78, scout.mine);
                yield return Frames(2);
                Assert.GreaterOrEqual(BitConverter.ToSingle(Field(scout.gameObject, "Scout", "shownFor", out _, out _, true).bytes, 0), 1000f);

                // One axis changed leaves the others as the match has them, whatever the object held
                var glider = Object.FindAnyObjectByType<Glider>();
                var goal = glider.goal;
                glider.goal = new Vector3(-50, -50, -50);
                serialized = new SerializedObject(glider);
                serialized.FindProperty("goal.y").floatValue = 6;
                serialized.ApplyModifiedProperties();
                Undo.FlushUndoRecordObjects();
                yield return Frames(2);
                var written = Field(glider.gameObject, "Glider", "goal", out _, out _).bytes;
                Assert.AreEqual(new Vector3(goal.x, 6, goal.z), new Vector3(BitConverter.ToSingle(written, 0), BitConverter.ToSingle(written, 4), BitConverter.ToSingle(written, 8)));
                scout.asked = 12; // Written by plain C#, and on its way to the simulation
                PurrInspected.Fill(scout.gameObject);
                Assert.AreEqual(12, scout.asked, "a write that waits to be sent");
                PurrRunner.current.Resume();
                yield return Until(() => scout.answered == 25, 10, "the simulation's view to answer what was asked");
            }
            yield return new ExitPlayMode();
        }

        // A field typed by an interface is shown through the one Unity saves in its place (PurrThroughDrawer)
        [UnityTest]
        public IEnumerator AnInspectedObjectShowsAFieldTypedByAnInterface()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Barracks.unity", OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start();
            {
                Sergeant sergeant = null;
                yield return Until(() =>
                {
                    sergeant = Object.FindAnyObjectByType<Sergeant>();
                    var r = PurrRunner.current;
                    return r != null && r.running && sergeant != null && !r.EntityOf(sergeant.gameObject).IsNull && sergeant.mark != null && sergeant.targets.Count == 2;
                }, 60, "the match to show the Sergeant with his marks");
                Assert.IsTrue(PurrRunner.current.Pause(), "the match pauses");
                yield return Frames(2);
                var serialized = new SerializedObject(sergeant);
                var mark = serialized.FindProperty("<mark>k__BackingField");
                var targets = serialized.FindProperty("<targets>k__BackingField");
                mark.objectReferenceValue = null;
                targets.arraySize = 0;
                serialized.ApplyModifiedPropertiesWithoutUndo();
                PurrInspected.Fill(sergeant.gameObject);
                serialized.Update();
                Assert.AreSame(sergeant.mark, mark.objectReferenceValue);
                Assert.AreEqual(2, targets.arraySize);
                Assert.AreSame(sergeant.targets[1], targets.GetArrayElementAtIndex(1).objectReferenceValue);
                PurrRunner.current.Resume();
            }
            yield return new ExitPlayMode();
        }

        // Unity makes its list of title bar items as the first component is drawn after the scripts load. The mark is in
        // it before that: an object's own header, laid out first, has the list made.
        [Test]
        public void TheMarkIsThereBeforeAComponentIsDrawn()
        {
            var go = new GameObject("Header");
            // A layout event as an Inspector's own drawing has it: batch mode opens no window to draw
            const BindingFlags any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            var state = Activator.CreateInstance(typeof(GUIUtility).Assembly.GetType("UnityEngine.ObjectGUIState"), true);
            Event.current = new Event { type = EventType.Layout };
            typeof(GUIUtility).GetMethod("BeginContainer", any, null, new[] { state.GetType() }, null).Invoke(null, new[] { state });
            try
            {
                Assert.AreEqual(EventType.Layout, Event.current?.type);
                Assert.IsTrue(PurrObjectHintsGUI.InstallHeaderItem(go), "this Unity has the list of title bar items, and takes the mark");
                Assert.AreEqual(1, PurrObjectHintsGUI.Installed(out var others), "the mark is in the list once");
                Assert.Greater(others, 0, "Unity's own items are still in it");
            }
            finally
            {
                typeof(GUIUtility).GetMethod("Internal_EndContainer", any).Invoke(null, null);
                ((IDisposable)state).Dispose();
                Object.DestroyImmediate(go);
            }
        }
    }
}
