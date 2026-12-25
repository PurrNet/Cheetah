using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.UI;

namespace Identities.Editor
{
    // How the project's prefab and scene were made: through Unity's own API, so every byte of them and of their
    // .meta files is Unity's. Run again when the game's classes change what a prefab or the scene holds, in a batch
    // editor (unity/tests/run.mjs --setup), and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.Setup.Make
    public static class Setup
    {
        const string BallPath = "Assets/Prefabs/Ball.prefab";
        const string ChainPath = "Assets/Prefabs/Chain.prefab";
        const string RaftPath = "Assets/Prefabs/Raft.prefab";
        const string ArenaPath = "Assets/Scenes/Arena.unity";
        const string GaugePath = "Assets/Prefabs/Gauge.prefab";
        const string SparkPath = "Assets/Prefabs/Spark.prefab";
        const string BurstPath = "Assets/Shown/Burst.prefab";
        const string ControllerPath = "Assets/Shown/Target.controller";

        // The two prefabs the schedule's hints are held to (Link.cs, Raft.cs; Chains.purr spawns them), alone
        // (unity/tests/run.mjs --chains):
        //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.Setup.MakeChains
        public static void MakeChains()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            AssetDatabase.Refresh();
            // A link under a link: the lower one's place in the world reads the upper one's
            var chain = new GameObject("Chain");
            chain.AddComponent<Link>().push = new Vector3(0, 0, 1);
            var lower = new GameObject("Lower");
            lower.transform.SetParent(chain.transform, false);
            lower.transform.localPosition = new Vector3(0, -1, 0);
            lower.AddComponent<Link>().push = new Vector3(1, 0, 0);
            PrefabUtility.SaveAsPrefabAsset(chain, ChainPath);
            Object.DestroyImmediate(chain);
            // A raft, with nothing above it and nothing under it
            var raft = new GameObject("Raft");
            raft.AddComponent<Raft>().drift = new Vector3(0, 0, 1);
            PrefabUtility.SaveAsPrefabAsset(raft, RaftPath);
            Object.DestroyImmediate(raft);
            AssetDatabase.SaveAssets();
        }

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            MakeChains();

            // The prefab the simulation spawns. It stands far from where a ball is ever made, so an object that woke
            // before the simulation placed it would say so (Probe).
            var ball = new GameObject("Ball");
            ball.transform.localPosition = new Vector3(100, 100, 100);
            ball.AddComponent<Mover>();
            ball.AddComponent<Ball>();
            ball.AddComponent<Probe>();
            // An entity under the ball's whose code never names its transform: the simulation holds no Transform
            // of it, and its object is where the prefab has it under its ball, wherever the ball flies
            var core = new GameObject("Core");
            core.transform.SetParent(ball.transform, false);
            core.transform.localPosition = new Vector3(0, 0.5f, 0);
            core.AddComponent<Health>();
            PrefabUtility.SaveAsPrefabAsset(ball, BallPath);
            Object.DestroyImmediate(ball);

            // What shown lines reach (Shown.cs). A gauge the simulation spawns by the thousand, with the plain
            // script its lines call; an effect plain C# makes, which is no entity; and an Animator's controller with
            // the trigger a hit sets, which nothing takes: it stays set for a test to read.
            Directory.CreateDirectory("Assets/Shown");
            AssetDatabase.Refresh();
            var gauge = new GameObject("Gauge");
            gauge.AddComponent<Shown.Gauge>().dial = gauge.AddComponent<Shown.Dial>();
            PrefabUtility.SaveAsPrefabAsset(gauge, GaugePath);
            Object.DestroyImmediate(gauge);
            // A spark the simulation spawns one of at a time, whose Awake plays its AudioSource and tells its Dial
            var spark = new GameObject("Spark");
            var kindled = spark.AddComponent<Shown.Spark>();
            kindled.pop = spark.AddComponent<AudioSource>();
            kindled.pop.playOnAwake = false;
            kindled.dial = spark.AddComponent<Shown.Dial>();
            PrefabUtility.SaveAsPrefabAsset(spark, SparkPath);
            Object.DestroyImmediate(spark);
            var effect = new GameObject("Burst");
            effect.AddComponent<ParticleSystem>();
            var burst = PrefabUtility.SaveAsPrefabAsset(effect, BurstPath);
            Object.DestroyImmediate(effect);
            AssetDatabase.DeleteAsset(ControllerPath);
            var controller = UnityEditor.Animations.AnimatorController.CreateAnimatorControllerAtPath(ControllerPath);
            controller.AddParameter("Hit", AnimatorControllerParameterType.Trigger);
            controller.layers[0].stateMachine.AddState("Idle");

            // The scene of placed objects: each with a simulated class is an entity, the rest is Unity's alone
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var launcher = new GameObject("Launcher");
            launcher.AddComponent<Launcher>();
            launcher.AddComponent<Mover>().velocity = new Vector3(1, 0, 0);

            var turner = new GameObject("Turner");
            turner.transform.localPosition = new Vector3(3, 0, 0);
            turner.AddComponent<Spinner>().turn = 90;
            var tip = new GameObject("Tip"); // An entity under an entity: it turns with its parent
            tip.transform.SetParent(turner.transform, false);
            tip.transform.localPosition = new Vector3(1, 0, 0);
            tip.AddComponent<Health>();

            var patient = new GameObject("Patient");
            patient.transform.localPosition = new Vector3(-3, 0, 0);
            patient.AddComponent<Health>().value = 50;
            patient.AddComponent<Probe>(); // What a scene's object saw of its entity as it woke, and since

            new GameObject("Scenery").transform.localPosition = new Vector3(0, -1, 0);

            // What plain C# reads of the match beyond numbers, and writes of this machine's own: the Scout, and the
            // plain script beside it that reads it (Lookout)
            var scout = new GameObject("Scout");
            scout.transform.localPosition = new Vector3(0, 0, -4);
            scout.AddComponent<Scout>();
            scout.AddComponent<Lookout>();

            // The clock, properties with code, `null` as C# writes it and Unity's math a line each,
            // each on an object of its own: what the match does with them is
            // read from its packet (Assets/Tests/Play/MatchTests.Clock.cs)
            new GameObject("Timer").AddComponent<Timer>();

            var ember = new GameObject("Ember"); // Destroys itself half a second in, by the match's clock
            ember.transform.localPosition = new Vector3(0, 0, 4);
            ember.AddComponent<Ember>();
            ember.AddComponent<Health>().value = 30;

            var knight = new GameObject("Knight");
            knight.AddComponent<Armor>();
            knight.AddComponent<Squire>(); // Plain C# that reads the Armor through its properties

            var seeker = new GameObject("Seeker").AddComponent<Seeker>();
            seeker.target = ember.GetComponent<Health>();
            seeker.spare = patient.GetComponent<Health>();

            var glider = new GameObject("Glider");
            glider.transform.localPosition = new Vector3(-2, 3, 5);
            glider.AddComponent<Glider>();

            // Shown lines (Shown.cs): the plan's Health with Unity's own Animator, AudioSource and Image to reach.
            // It moves, so where the simulation has it is not where the scene put it; and it starts hurt, so what
            // its first frame shows is the match's value and not the Image's own.
            var target = new GameObject("Target");
            target.transform.localPosition = new Vector3(0, 0, 6);
            target.AddComponent<Mover>().velocity = new Vector3(0, 0, 1);
            Reach(target.AddComponent<Shown.Health>(), controller, burst.GetComponent<ParticleSystem>(), true).health = 80;
            // ...and one whose Animator nobody assigned: its first shown line throws, at the game's own line
            var bare = new GameObject("Bare");
            bare.transform.localPosition = new Vector3(4, 0, 6);
            Reach(bare.AddComponent<Shown.Health>(), controller, burst.GetComponent<ParticleSystem>(), false);
            // What makes gauges by the thousand for the measures
            var flood = new GameObject("Flood");
            flood.transform.localPosition = new Vector3(-6, 0, 6);
            flood.AddComponent<Shown.Flood>();

            EditorSceneManager.SaveScene(scene, ArenaPath);
            // The match starts with Build Settings' first scene
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(ArenaPath, true) };
            AssetDatabase.SaveAssets();
        }

        // Gives a Health the Unity objects its lines reach, on its own GameObject and under it: an Animator (with
        // `animated`), an AudioSource that plays nothing by itself, and an Image under it that no class makes an
        // entity of.
        static Shown.Health Reach(Shown.Health health, RuntimeAnimatorController controller, ParticleSystem effect, bool animated)
        {
            var on = health.gameObject;
            if (animated)
            {
                health.animator = on.AddComponent<Animator>();
                health.animator.runtimeAnimatorController = controller;
            }
            health.hitSound = on.AddComponent<AudioSource>();
            health.hitSound.playOnAwake = false;
            var bar = new GameObject("Bar", typeof(RectTransform));
            bar.transform.SetParent(on.transform, false);
            health.healthBar = bar.AddComponent<Image>();
            health.healthBar.type = Image.Type.Filled;
            health.deathEffect = effect;
            return health;
        }
    }
}
