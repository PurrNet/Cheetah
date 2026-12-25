// What a Unity developer writes without thinking, in a match Unity plays: a
// coroutine, Invoke, a delayed Destroy, properties with code, `?.` and `??`, SmoothDamp, the rolls inside a circle and
// a sphere, a rotation's angles and the log's kinds. Each is the simulation's, compiled from the game's C# as Unity
// compiles it, and what it did is read from the match's packet; Unity's own functions are called here beside it.

using System.Collections;
using System.Text.RegularExpressions;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        // A scene's object by its name, asleep or not: the Ember's is put to sleep once its entity is gone
        static GameObject Placed(string name)
        {
            foreach (var root in SceneManager.GetActiveScene().GetRootGameObjects())
            {
                if (root.name == name) return root;
            }
            Assert.Fail($"the Arena scene has no {name}");
            return null;
        }

        unsafe bool BoolOf(GameObject item, string component, string field)
        {
            var row = Row(item, component);
            Assert.IsTrue(row != null, $"the packet has {component} for {item.name}");
            return *(row + runner.schema.Type(runner.schema.TypeIndex(component)).Field(field).offset) != 0;
        }

        // The `index`th float of a field that is a vector
        unsafe float FloatAt(GameObject item, string component, string field, int index)
        {
            var row = Row(item, component);
            Assert.IsTrue(row != null, $"the packet has {component} for {item.name}");
            return *(float*)(row + runner.schema.Type(runner.schema.TypeIndex(component)).Field(field).offset + 4 * index);
        }

        Vector3 Vector3Of(GameObject item, string component, string field)
        {
            return new Vector3(FloatAt(item, component, field, 0), FloatAt(item, component, field, 1), FloatAt(item, component, field, 2));
        }

        [UnityTest]
        public IEnumerator ACoroutineAnInvokeAndADelayedDestroyRunOnTheMatchsClock()
        {
            const string Timer = "Identities.Timer";
            var timer = Placed("Timer");
            var ember = Placed("Ember");
            // Unity runs none of it: the class has no Start for Unity to run as a coroutine of its own, and its handlers
            // of `EarlySpawned` and `Spawned` have names Unity sends nothing to, renamed as the simulation's (`<Purr>OnSpawned`)
            Assert.IsNull(typeof(Timer).GetMethod("Start", Declared), "Unity finds a Start to run as its own coroutine");
            Assert.IsNull(typeof(Timer).GetMethod("Awake", Declared));
            Assert.IsNotNull(typeof(Timer).GetMethod("<Purr>OnSpawned", Declared));

            yield return Until(() => IntOf(timer, Timer, "ticks") >= 60, 20, "the Timer's sixtieth tick");
            int At(string field) => IntOf(timer, Timer, field);
            var ticks = At("ticks");

            // The handler of `Spawned` that is a coroutine began before the first tick, and each wait is the match's: 0.2 seconds
            // are twelve of its sixty ticks a second, `yield return null` is one, and WaitUntil goes on in the tick
            // its test first holds (Update sets `ready` in the twentieth)
            Assert.AreEqual(0, At("started"), "OnSpawned began before the first tick");
            Assert.AreEqual(13, At("afterSeconds"), "WaitForSeconds(0.2f) from before the first tick: twelve ticks pass, and it goes on at the end of the thirteenth");
            Assert.AreEqual(14, At("afterNull"), "yield return null is one tick");
            Assert.AreEqual(20, At("afterUntil"), "WaitUntil goes on at the end of the tick its test holds in");

            // Invoke(0.3f) asked for in OnEarlySpawned is eighteen ticks, and InvokeRepeating(0.2f, 0.5f) twelve and then every thirty
            Assert.AreEqual(19, At("rang"), "Invoke(nameof(Ring), 0.3f) from OnEarlySpawned");
            Assert.AreEqual(13, At("firstChime"), "InvokeRepeating's first call");
            Assert.AreEqual(1 + (ticks - 13) / 30, At("chimes"), $"InvokeRepeating every thirty ticks, by tick {ticks}");

            // A coroutine Update started in its fifth tick ran until its first wait inside StartCoroutine, went on
            // once a tick, and stopped where StopCoroutine found it in the twelfth
            Assert.IsTrue(BoolOf(timer, Timer, "blinking"), "the line after StartCoroutine saw what the coroutine did before its first wait");
            Assert.AreEqual(12, At("stoppedAt"));
            Assert.AreEqual(7, At("counted"), "once inside the call, then at the end of ticks 6 to 11: stopped in the twelfth, it never went on again");
            // ...and one with a parameter, three waits of 0.1 seconds: six ticks each
            Assert.AreEqual(3, At("blinks"));
            Assert.AreEqual(23, At("blinkedAt"), "three waits of six ticks from the fifth tick");
            Debug.Log($"[measured] the match's clock, Unity {Application.unityVersion}: a Start coroutine went on in ticks {At("afterSeconds")}, {At("afterNull")} and {At("afterUntil")}, Invoke called in tick {At("rang")}, InvokeRepeating first in tick {At("firstChime")} and {At("chimes")} times by tick {ticks}");

            // A loop over what is found that waits, in Unity's own spelling (`foreach (var health in
            // FindObjectsOfType<Health>()) { ...; yield return null; }`), started in the forty-fifth tick: it goes
            // over the Healths there were then, one a tick. A method Update calls counted them in that tick with
            // `FindObjectsByType<Health>(FindObjectsSortMode.None)`, and Unity's own search, asked here, finds as
            // many: the Ember's went with its entity in the thirty-first tick, and its object is asleep.
            var found = At("found");
            Assert.GreaterOrEqual(found, 2, "the Arena has Healths that outlive the Ember");
            Assert.AreEqual(SceneObjects.All<Health>().Length, found, "the simulation finds the Healths Unity's own search does");
            Assert.AreEqual(found, At("swept"), "the loop that waits came to each Health there was as it started");
            Assert.AreEqual(45 + found, At("sweptAt"), "one a tick from the forty-fifth");

            // Destroy(gameObject, 0.5f) from the Ember's Start is thirty ticks: its entity went at the end of the
            // thirty-first, which the Seeker's first tick without it says (below), and the scene's object is asleep
            // and shows none
            Assert.IsFalse(ember.activeSelf, "the Ember's object is put to sleep once its entity is destroyed");
            Assert.AreEqual(default(PurrNet.Cheetah.Entity), ember.GetComponent<Ember>().entity);
            Assert.AreEqual(32, IntOf(Placed("Seeker"), "Identities.Seeker", "goneAt"), "the Ember was gone in the thirty-second tick");
            // Unity's own clock ran none of it: a destroyed GameObject would be null here
            Assert.IsTrue(ember != null, "Unity destroyed the object: the simulation hides a scene's object, and Destroy's own timer isn't Unity's");
        }

        [UnityTest]
        public IEnumerator PropertiesWithCodeAreTheMatchsToTheSimulationAndToPlainCode()
        {
            const string Armor = "Identities.Armor";
            var knight = Placed("Knight");
            var armor = knight.GetComponent<Armor>();
            var squire = knight.GetComponent<Squire>();
            yield return Until(() => IntOf(knight, Armor, "plates") == 3, 10, "the packet to have the Knight's Armor");

            // Plain C# of another assembly reads a property whose code uses the class's fields: this frame's values
            Assert.AreEqual(3, armor.Plates);
            Assert.IsFalse(armor.Broken);
            Assert.AreEqual("3/5", armor.Label, "a property only plain C# reads is C#'s own");

            // The simulation sets through the property's `set`, which clamps: a command's `Plates -= by`
            armor.Hit(2);
            yield return Until(() => IntOf(knight, Armor, "worn") == 1, 10, "the match to run the first Hit");
            Assert.AreEqual(1, IntOf(knight, Armor, "plates"));
            Assert.AreEqual(1, armor.Plates);
            Assert.IsFalse(armor.Broken);
            armor.Hit(9);
            yield return Until(() => IntOf(knight, Armor, "worn") == 2, 10, "the match to run the second Hit");
            Assert.AreEqual(0, IntOf(knight, Armor, "plates"), "the set clamps at nothing");
            Assert.AreEqual(0, armor.Plates);
            Assert.IsTrue(armor.Broken, "plain C# reads `Broken` from the match's plates");
            // ...and reads its own property each tick (Wear counts the ticks it is broken for)
            yield return Until(() => IntOf(knight, Armor, "brokenFor") >= 3, 10, "the simulation to read `Broken` for three ticks");
            // The game's own plain C# beside it read the same in its Update
            yield return null;
            Assert.IsTrue(squire.broken);
            Assert.AreEqual(0, squire.plates);
            Assert.AreEqual("0/5", squire.label);

            armor.Mend(99);
            yield return Until(() => IntOf(knight, Armor, "mended") == 1, 10, "the match to run Mend");
            Assert.AreEqual(5, IntOf(knight, Armor, "plates"), "the set clamps at the most");
            var brokenFor = IntOf(knight, Armor, "brokenFor");
            yield return Seconds(0.2f);
            Assert.AreEqual(brokenFor, IntOf(knight, Armor, "brokenFor"), "mended, it isn't broken to the simulation");
            Assert.AreEqual(5, armor.Plates);
            Assert.IsFalse(armor.Broken);
            Assert.IsFalse(squire.broken);
            Assert.AreEqual(5, squire.plates);
            Assert.AreEqual("5/5", squire.label);

            // A property over a [Local] field is this machine's: plain C# sets it, and its `set` runs as C#
            Assert.AreEqual(12, squire.shown, "the Squire set `Shown` to plates + 1, which the set doubles");
            armor.Shown = 21;
            Assert.AreEqual(42, armor.Shown);
            Assert.AreEqual(42, armor.shown);
        }

        [UnityTest]
        public IEnumerator NullAsCSharpWritesItAsksWhetherTheEntityIsThereNow()
        {
            const string Seeker = "Identities.Seeker";
            var seeker = Placed("Seeker");
            yield return Until(() => IntOf(seeker, Seeker, "goneAt") > 0 && IntOf(seeker, Seeker, "ticks") > IntOf(seeker, Seeker, "goneAt"), 20, "the Seeker's target, the Ember, to be gone for a tick");
            int At(string field) => IntOf(seeker, Seeker, field);

            // While the Ember was there (its Health starts at 30 and gains one a tick): `target?.value ?? -1` read
            // it, as `if (target != null)` on the same tick did, and each other form agreed
            var last = At("lastThere");
            Assert.That(last, Is.InRange(59, 61), "the Ember's health in the last tick it was there");
            Assert.AreEqual(last, At("readThere"), "`target?.value ?? -1`");
            Assert.AreEqual(last, At("eitherThere"), "`target ?? spare` was the target");
            Assert.AreEqual(last, At("keptThere"), "`int? found = target?.value;`");
            Assert.IsTrue(BoolOf(seeker, Seeker, "aboveThere"), "`target?.value > 10`");
            Assert.IsFalse(BoolOf(seeker, Seeker, "nothingThere"), "`target?.value == null`");

            // Once it is destroyed each asks and finds none, where Unity's `?.` would pass a destroyed object
            Assert.AreEqual(32, At("goneAt"));
            Assert.AreEqual(-1, At("read"));
            Assert.IsFalse(BoolOf(seeker, Seeker, "above"), "a comparison with nothing is false");
            Assert.IsTrue(BoolOf(seeker, Seeker, "nothing"));
            Assert.AreEqual(-4, At("kept"), "a kept `int?` is null");
            // ...`target ?? spare` is the spare, the Patient (50 and rising to 100)
            Assert.That(At("eitherValue"), Is.InRange(50, 100));

            // A reference that never named anything
            Assert.AreEqual(-1, At("readNobody"));
            Assert.IsTrue(BoolOf(seeker, Seeker, "nobodyNothing"));
            Assert.That(At("viaNobody"), Is.InRange(50, 100), "`nobody ?? spare`, then `?.value`");
            // `??=` on a value fills it once, and on a reference that names nothing too
            Assert.AreEqual(7, At("sure"));
            var filled = seeker.GetComponent<Seeker>().filled;
            Assert.IsNotNull(filled, "`filled ??= spare;` filled the reference");
            Assert.AreSame(patient.GetComponent<Health>(), filled);
        }

        [UnityTest]
        public IEnumerator UnitysMathALineEachIsUnitysOwnInAMatch()
        {
            const string Glider = "Identities.Glider";
            var glider = Placed("Glider");
            yield return Until(() => IntOf(glider, Glider, "ticks") >= 45, 20, "the Glider's forty-fifth tick");
            var ticks = IntOf(glider, Glider, "ticks");

            // Unity's own SmoothDamp, called as many times as the match has run ticks, with the tick's length as
            // the step: the simulation's is the same code in `float`. A Mono editor of Unity 6 works a `float`
            // expression in `double`, so each of its calls may be one step of a float away (notes, SmoothDamp).
            // A float of the match is shown to Unity blended between the last tick's value and this one's, as a
            // view has it, and a whole number is not: `beat` is one more each tick, so how far
            // this frame is into its tick is what `beat` is over the tick before, and each value is held against
            // Unity's own after one call fewer and after as many, blended as far.
            const float step = 1f / 60f, smoothTime = 0.3f;
            var into = FloatOf(glider, Glider, "beat") - (ticks - 1);
            Assert.That(into, Is.InRange(0f, 1f), $"`beat` is between {ticks - 1} and {ticks}");
            float level = 0, levelSpeed = 0, limited = 0, limitedSpeed = 0, heading = 350, headingSpeed = 0;
            Vector2 flat = default, flatSpeed = default;
            Vector3 at = new Vector3(-2, 3, 5), speed = default, goal = new Vector3(2, 1, -1);
            float levelWas = 0, levelSpeedWas = 0, limitedWas = 0, headingWas = 0;
            Vector2 flatWas = default;
            Vector3 atWas = default;
            for (var i = 0; i < ticks; i++)
            {
                levelWas = level;
                levelSpeedWas = levelSpeed;
                limitedWas = limited;
                headingWas = heading;
                flatWas = flat;
                atWas = at;
                level = Mathf.SmoothDamp(level, 10f, ref levelSpeed, smoothTime, Mathf.Infinity, step);
                limited = Mathf.SmoothDamp(limited, 10f, ref limitedSpeed, smoothTime, 4f, step);
                heading = Mathf.SmoothDampAngle(heading, 10f, ref headingSpeed, smoothTime, Mathf.Infinity, step);
                flat = Vector2.SmoothDamp(flat, new Vector2(3f, -4f), ref flatSpeed, smoothTime, Mathf.Infinity, step);
                at = Vector3.SmoothDamp(at, goal, ref speed, smoothTime, Mathf.Infinity, step);
            }
            const float near = 2e-4f;
            var worst = 0f;
            void Same(float was, float now, float match, string what)
            {
                var unity = was + (now - was) * into;
                worst = Mathf.Max(worst, Mathf.Abs(unity - match));
                Assert.AreEqual(unity, match, near, $"{what} after {ticks} ticks, {into} of the way from {was} to {now}");
            }
            Same(levelWas, level, FloatOf(glider, Glider, "level"), "Mathf.SmoothDamp");
            Same(levelSpeedWas, levelSpeed, FloatOf(glider, Glider, "levelSpeed"), "Mathf.SmoothDamp's speed");
            Same(limitedWas, limited, FloatOf(glider, Glider, "limited"), "Mathf.SmoothDamp with a limit");
            Same(headingWas, heading, FloatOf(glider, Glider, "heading"), "Mathf.SmoothDampAngle");
            Same(flatWas.x, flat.x, FloatAt(glider, Glider, "flat", 0), "Vector2.SmoothDamp's x");
            Same(flatWas.y, flat.y, FloatAt(glider, Glider, "flat", 1), "Vector2.SmoothDamp's y");
            var placed = Vector3Of(glider, "Transform", "localPosition");
            Same(atWas.x, at.x, placed.x, "Vector3.SmoothDamp's x, the entity's own place");
            Same(atWas.y, at.y, placed.y, "Vector3.SmoothDamp's y");
            Same(atWas.z, at.z, placed.z, "Vector3.SmoothDamp's z");
            Assert.Greater(heading, 359f, "the angle went the short way, through 360, and SmoothDampAngle doesn't wrap its result");
            Assert.Less(limited, level, "a limit of 4 a second holds the limited one back");
            // The search from Mathf.Infinity found the lesser of the two
            Assert.AreEqual(FloatOf(glider, Glider, "limited"), FloatOf(glider, Glider, "least"), 1e-5f);
            Debug.Log($"[measured] SmoothDamp in a match against Unity {Application.unityVersion}'s own, {ticks} calls of each kind: at most {worst:G3} apart");

            // The rolls lie inside, and reach out: a point spread evenly over a disc is past half its radius three
            // times in four
            var rolls = IntOf(glider, Glider, "rolls");
            Assert.GreaterOrEqual(rolls, 45);
            Assert.AreEqual(rolls, IntOf(glider, Glider, "inCircle"), "every Random.insideUnitCircle lies inside");
            Assert.AreEqual(rolls, IntOf(glider, Glider, "inSphere"), "every Random.insideUnitSphere lies inside");
            Assert.Greater(FloatOf(glider, Glider, "farthestInCircle"), 0.5f);
            Assert.Greater(FloatOf(glider, Glider, "farthestInSphere"), 0.5f);

            // A rotation's angles: those it was made from, and the entity's own (its turn is its tick, in degrees),
            // each against Unity's own
            var made = Quaternion.Euler(30f, 40f, 50f).eulerAngles;
            var angles = Vector3Of(glider, Glider, "angles");
            Assert.Less(Vector3.Distance(made, angles), 0.002f, $"Quaternion.Euler(30, 40, 50).eulerAngles: Unity's {made}, the match's {angles}");
            var own = Vector3Of(glider, Glider, "ownAngles");
            var unitys = Vector3.Lerp(Quaternion.Euler(0f, ticks - 1, 0f).eulerAngles, Quaternion.Euler(0f, ticks, 0f).eulerAngles, into);
            Assert.Less(Vector3.Distance(unitys, own), 0.002f, $"transform.localEulerAngles after {ticks} ticks: Unity's {unitys}, the match's {own}");
            // ...and Unity's Transform shows the rotation the simulation set
            Assert.Less(Quaternion.Angle(Quaternion.Euler(0f, ticks, 0f), glider.transform.localRotation), 1.1f);

            // The log's kinds are lines of the match's log that start with the word, plain lines in Unity's Console,
            // each with the C# line that said it under it, which the Console links
            LogAssert.Expect(LogType.Log, new Regex("^Warning: the glider has warned 1\n\\(at <a href=\"Assets/Game/Glider\\.cs\" line=\"89\">Assets/Game/Glider\\.cs:89</a>\\)$"));
            LogAssert.Expect(LogType.Log, new Regex("^Error: the glider is past 1\n\\(at <a href=\"Assets/Game/Glider\\.cs\" line=\"90\">Assets/Game/Glider\\.cs:90</a>\\)$"));
            glider.GetComponent<Glider>().Warn();
            yield return Until(() => IntOf(glider, Glider, "warned") == 1, 10, "the match to run Warn");
            yield return null;
        }

        // Bearings is plain C#: here Unity's own functions answer, and in the Glider the match's
        [UnityTest]
        public IEnumerator UnitysDirectionsAndColorsAreUnitysOwnInAMatch()
        {
            const int Kinds = 13;
            string[] names = { "RotateTowards", "RotateTowards by a length too", "Slerp", "SlerpUnclamped", "OrthoNormalize's normal", "OrthoNormalize's tangent",
                "OrthoNormalize's binormal", "ToAngleAxis's angle", "ToAngleAxis's axis", "HSVToRGB", "HSVToRGB, not hdr", "RGBToHSV", "the powers of two" };
            var glider = Placed("Glider").GetComponent<Glider>();
            yield return Until(() => glider.bearings.Count >= Kinds * Bearings.Count, 20, "the Glider's bearings");
            var wrong = new System.Text.StringBuilder();
            var apart = 0;
            for (var kind = 0; kind < Kinds; kind++)
            {
                var shown = 0;
                for (var i = 0; i < Bearings.Count; i++)
                {
                    var unitys = Bearings.Of(kind, i);
                    var matchs = glider.bearings[kind * Bearings.Count + i];
                    if (Vector3.Distance(unitys, matchs) <= (kind == 7 ? 0.05f : kind == 8 ? 0.002f : 0.0005f) * Mathf.Max(1f, unitys.magnitude * 0.1f)) continue;
                    apart++;
                    if (shown++ < 8) wrong.Append($"\n{names[kind]} {i}: Unity's {unitys:F4}, the match's {matchs:F4}");
                }
                if (shown > 8) wrong.Append($"\n...{names[kind]}: {shown} of {Bearings.Count}");
            }
            Assert.AreEqual(0, apart, $"{apart} of {Kinds * Bearings.Count} answers aren't Unity's:{wrong}");
        }
    }
}
