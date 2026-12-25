// The arena played in the editor, as the owner's Play plays it: the scene loads, its runner starts the match, the
// host's player joins it and gets a body, and the test is the keyboard (the runner's EditInput, as a bot or a replay
// would hold keys). Nothing is drawn (-nographics): what a picture would have shown is checked by geometry instead.

using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Demo.Tests
{
    public class ArenaTests
    {
        PurrRunner runner;
        Hud hud;
        readonly HashSet<string> held = new HashSet<string>(); // Keys the test holds, as the Input System names them

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return SceneManager.LoadSceneAsync("Arena", LoadSceneMode.Single);
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "the arena's scene has its runner");
            hud = Object.FindAnyObjectByType<Hud>();
            Assert.IsNotNull(hud, "the arena's scene has its panel");
            yield return Until(() => runner.running, 30, "the game to start (Library/Purr has the build the launch before this one made)");
            runner.editInput += Hold;
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            held.Clear();
            if (runner != null)
            {
                runner.editInput -= Hold;
                Object.Destroy(runner.gameObject);
            }
            // The runner keeps the scene's transport through scene loads (DontDestroyOnLoad): the next test's scene
            // brings its own
            var network = GameObject.Find("Network");
            if (network != null) Object.Destroy(network);
            yield return null;
        }

        void Hold(ref PurrEmbedInput input)
        {
            foreach (var key in held) Assert.IsTrue(input.Hold(key), $"Purr's keyboard has {key}");
        }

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

        static IEnumerator Seconds(float seconds)
        {
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < seconds) yield return null;
        }

        // The host's own body: the one its player owns
        static Player Mine()
        {
            foreach (var player in SceneObjects.All<Player>())
            {
                if (Shown(player) && player.isOwner) return player;
            }
            return null;
        }

        [UnityTest]
        public IEnumerator TheHostsPlayerGetsABodyItOwnsAndItsKeysMoveIt()
        {
            // In its player's colour from the first frame it is shown, never the prefab's white: its [View] is called in
            // the frame that shows it. Its colour is read as that frame's check finds it shown
            Player first = null;
            var atFirst = Color.clear;
            yield return Until(() =>
            {
                foreach (var player in SceneObjects.All<Player>())
                {
                    if (!Shown(player)) continue;
                    first = player;
                    atFirst = player.GetComponent<Renderer>().material.color;
                    return true;
                }
                return false;
            }, 30, "a body to be shown");
            var own = Colors.Of(first.number);
            Assert.Less(Mathf.Abs(atFirst.r - own.r) + Mathf.Abs(atFirst.g - own.g) + Mathf.Abs(atFirst.b - own.b), 0.01f,
                $"the body is {Colors.Name(first.number)} in the first frame it is shown: its colour then was {atFirst}");

            Player body = null;
            yield return Until(() => (body = Mine()) != null, 30, "the host's player to join and be shown a body it owns (Player.isOwner)");
            yield return Until(() => body.HasComponent<Owner>(), 10, "the body to have an Owner, which plain C# asks of the entity it shows");
            Assert.AreEqual(0, body.number, "the first to join is number 0");
            Assert.AreEqual(3, body.hp, "a body starts with 3 hp");
            Assert.AreEqual(new Vector3(-9, 1, -5), body.home, "the first body's corner");
            yield return Until(() => (body.transform.position - body.home).magnitude < 0.01f, 10, "the body to be shown in its corner");

            // D is Horizontal's positive key: held for a second, the body goes right at 6 metres a second
            held.Add("d");
            yield return Seconds(1);
            held.Clear();
            var moved = body.transform.position - body.home;
            Assert.Greater(moved.x, 2f, $"D moved the body right: it is at {body.transform.position}");
            Assert.Less(Mathf.Abs(moved.z), 0.2f, $"...and not up or down: it is at {body.transform.position}");
            Assert.AreEqual(1f, body.transform.position.y, 0.01f, "it stays on the floor");
            // It faces where it went: its PurrRigidbody's rotation was set from the move
            Assert.Greater(Vector3.Dot(body.transform.forward, Vector3.right), 0.99f, $"it faces right: its forward is {body.transform.forward}");
            // Let go, it stops
            var at = body.transform.position;
            yield return Seconds(0.5f);
            var still = body.transform.position;
            yield return Seconds(0.5f);
            Assert.Less((body.transform.position - still).magnitude, 0.01f, $"with no key held it stays: {still} then {body.transform.position} (let go at {at})");
        }

        // Restart, the panel's button: the arena's [Command], which loads the scene again at one tick. What comes is a new
        // copy of it (SceneManager.LoadScene, as Unity's), so every object is another: the old panel goes, there is one
        // arena again, and the host's body is the new arena's. Returns with the new panel in `hud`.
        IEnumerator Restart(string what)
        {
            var before = hud;
            hud.Restart();
            yield return Until(() => before == null && SceneObjects.All<Hud>().Length == 1 && SceneObjects.All<Arena>().Length == 1 && Mine() != null, 15,
                $"Restart to load the arena again ({what}): the old panel gone ({(before == null ? "it is" : "it isn't")}), one panel ({SceneObjects.All<Hud>().Length}), one arena ({SceneObjects.All<Arena>().Length}) and the host's body");
            hud = SceneObjects.All<Hud>()[0];
            Assert.AreEqual(1, SceneManager.sceneCount - (SceneManager.GetSceneByName("DontDestroyOnLoad").isLoaded ? 1 : 0), "one copy of the arena's scene once the old one went");
        }

        static Crate CrateAt(Vector3 home)
        {
            foreach (var crate in SceneObjects.All<Crate>())
            {
                if ((crate.home - home).magnitude < 0.01f) return crate;
            }
            return null;
        }

        // The game as a person plays it: the body pushes a crate (a PurrRigidbody and Unity's BoxCollider), Restart puts it
        // back, Space fires until a target goes down and gives the host a point, and Restart brings the target up and
        // the score back to nothing
        [UnityTest]
        public IEnumerator ItPushesACrateShootsATargetDownAndRestartPutsItAllBack()
        {
            Player body = null;
            yield return Until(() => (body = Mine()) != null, 30, "the host's body");
            yield return Until(() => (body.transform.position - body.home).magnitude < 0.01f, 10, "the body to be shown in its corner");
            var crate = CrateAt(new Vector3(0, 0.5f, -5));
            Assert.IsNotNull(crate, "the crate on the south side, in the body's way east");
            Assert.IsTrue(crate.TryGetComponent<PurrRigidbody>(out _) && !crate.TryGetComponent<Rigidbody>(out _) && crate.TryGetComponent<BoxCollider>(out _), "a crate is the package's PurrRigidbody and Unity's BoxCollider, with no Rigidbody of Unity's");

            // D for two and a half seconds: the body goes east along the south side and pushes the crate
            held.Add("d");
            yield return Seconds(2.5f);
            held.Clear();
            yield return Seconds(0.5f);
            Assert.Greater(crate.transform.position.x, 1f, $"the body pushed the crate east: it is at {crate.transform.position}");
            var pushed = crate.transform.position;

            // Restart: the crate the new arena has is where the scene has it, and so is the host's new body
            yield return Restart("after the push");
            body = Mine();
            crate = CrateAt(new Vector3(0, 0.5f, -5));
            Assert.IsNotNull(crate, "the new arena's crate on the south side");
            yield return Until(() => (crate.transform.position - crate.home).magnitude < 0.05f && (body.transform.position - body.home).magnitude < 0.05f, 10,
                $"the crate back (it is at {crate.transform.position}) and the body in its corner (it is at {body.transform.position})");

            // W for a moment turns the body north, toward the first target's path; then Space, held, fires every
            // eight ticks until the target has had three hits
            held.Add("w");
            yield return Seconds(0.1f);
            held.Clear();
            Assert.Greater(Vector3.Dot(body.transform.forward, Vector3.forward), 0.99f, $"W turned the body north: its forward is {body.transform.forward}");
            var targets = SceneObjects.All<Target>();
            var bullets = 0;
            var lowest = 3;
            Target down = null;
            held.Add("space");
            yield return Until(() =>
            {
                bullets = Mathf.Max(bullets, SceneObjects.All<Bullet>().Length);
                foreach (var target in targets)
                {
                    lowest = Mathf.Min(lowest, target.hp);
                    if (target.down) down = target;
                }
                return down != null;
            }, 30, "a target to go down under the body's fire");
            held.Clear();
            Assert.Greater(bullets, 0, "Space made bullets");
            Assert.Less(lowest, 3, "a target lost hp");
            yield return Until(() => down.transform.position.y < -3f, 2, $"the target that went down to be shown under the floor: it is at {down.transform.position}");
            yield return Until(() => body.score == 1, 5, $"the host to have the point (its score is {body.score})");
            yield return Until(() => hud.Scores.Contains("Blue (you): 1 point, 3 hp"), 5, $"the panel to say it: {hud.Scores}");

            // Restart while the target is down: the new arena's is up whole, and the new body's score is nothing
            var downName = down.name;
            yield return Restart("with a target down");
            body = Mine();
            down = Array.Find(SceneObjects.All<Target>(), target => target.name == downName);
            Assert.IsNotNull(down, $"the new arena's {downName}");
            yield return Until(() => !down.down && down.hp == 3 && Mathf.Abs(down.transform.position.y - 0.8f) < 0.05f && body.score == 0, 10,
                $"the target back (down {down.down}, hp {down.hp}, at {down.transform.position}) and the score 0 ({body.score})");
            yield return Until(() => hud.Scores.Contains("Blue (you): 0 points, 3 hp"), 5, $"the panel to say it: {hud.Scores}");
            Debug.Log($"[Arena] the game: the body pushed a crate to {pushed} and Restart put it back; {bullets} bullet(s) in the air at most, {downName} went down and the host scored 1; Restart brought it back and the score to 0");
        }

        // What a picture of the arena would show after a few seconds of play, checked without drawing it: every body,
        // crate and target is a mesh with a material, standing on the floor, inside the camera's view; a light is
        // on; the panel says the score
        [UnityTest]
        public IEnumerator ThePictureHasTheArenaInView()
        {
            yield return Until(() => Mine() != null, 30, "the host's body");
            yield return Seconds(3);
            var camera = Camera.main;
            Assert.IsNotNull(camera, "the scene has a main camera");
            Assert.IsTrue(camera.isActiveAndEnabled, "the camera is on");
            var planes = GeometryUtility.CalculateFrustumPlanes(camera);
            var lights = SceneObjects.All<Light>();
            Assert.IsTrue(Array.Exists(lights, light => light.isActiveAndEnabled && light.type == LightType.Directional && light.intensity > 0.5f), "a directional light is on");
            var floor = GameObject.Find("Floor");
            Assert.IsNotNull(floor, "the arena has its floor");
            var ground = floor.GetComponent<Renderer>().bounds;
            Assert.IsTrue(GeometryUtility.TestPlanesAABB(planes, ground), "the floor is in view");

            var seen = new List<string>();
            void Looks(Component item)
            {
                var renderer = item.GetComponent<MeshRenderer>();
                Assert.IsNotNull(renderer, $"{item.name} has a MeshRenderer");
                Assert.IsTrue(renderer.enabled && renderer.gameObject.activeInHierarchy, $"{item.name}'s renderer is on");
                Assert.IsNotNull(renderer.sharedMaterial, $"{item.name} has a material");
                Assert.AreEqual("Standard", renderer.sharedMaterial.shader.name, $"{item.name}'s material is of the Standard shader");
                var mesh = item.GetComponent<MeshFilter>();
                Assert.IsTrue(mesh != null && mesh.sharedMesh != null && mesh.sharedMesh.vertexCount > 0, $"{item.name} has a mesh");
                var bounds = renderer.bounds;
                Assert.IsTrue(GeometryUtility.TestPlanesAABB(planes, bounds), $"{item.name} is inside the camera's view: its bounds are {bounds}");
                Assert.IsTrue(bounds.center.x > ground.min.x && bounds.center.x < ground.max.x && bounds.center.z > ground.min.z && bounds.center.z < ground.max.z,
                    $"{item.name} is over the floor: {bounds.center}");
                Assert.AreEqual(ground.max.y, bounds.min.y, 0.05f, $"{item.name} stands on the floor: its bottom is at {bounds.min.y}");
                seen.Add(item.name);
            }
            var players = SceneObjects.All<Player>();
            Assert.AreEqual(1, players.Length, "one body, the host's");
            foreach (var player in players) Looks(player);
            var crates = SceneObjects.All<Crate>();
            Assert.AreEqual(6, crates.Length, "six crates");
            foreach (var crate in crates) Looks(crate);
            var targets = SceneObjects.All<Target>();
            Assert.AreEqual(3, targets.Length, "three targets");
            foreach (var target in targets) Looks(target);
            // The body's colour is its player's, which its [View] gives the renderer: Blue for the first
            var blue = Colors.Of(0);
            var shade = players[0].GetComponent<Renderer>().material.color;
            Assert.Less(Mathf.Abs(shade.r - blue.r) + Mathf.Abs(shade.g - blue.g) + Mathf.Abs(shade.b - blue.b), 0.01f, $"the first body is Blue: its colour is {shade}");
            StringAssert.Contains("Blue (you): 0 points, 3 hp", hud.Scores, "the panel says the host's score");
            StringAssert.Contains("Playing alone", hud.Status, "the panel says the match is this machine's alone until it hosts or joins");
            Debug.Log($"[Arena] the picture: {seen.Count} objects in view ({string.Join(", ", seen)}); the panel says: {hud.Scores.Trim()}");
        }
    }
}
