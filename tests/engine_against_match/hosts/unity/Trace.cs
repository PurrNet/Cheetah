// What the trace has of a scene after a tick, read off its objects as any script of the game's would, in Unity's own run and
// in the match's alike.
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using UnityEngine;
using UnityEngine.LowLevel;
using UnityEngine.SceneManagement;

namespace EngineAgainstMatch
{
    sealed class Trace
    {
        static readonly Vector3 Nowhere = new Vector3(9999, 9999, 9999); // An object that's gone

        sealed class One
        {
            public Watched of;
            public GameObject item;
            public Component script;
            public MethodInfo read; // Reads/<script>.cs, as the package weaves what plain C# reads of a simulated script
            public readonly StringBuilder text = new StringBuilder();
        }

        readonly Scenario scenario;
        readonly List<One> all = new List<One>();
        public int Ticks { get; private set; }

        public Trace(Scenario scenario)
        {
            this.scenario = scenario;
            foreach (var of in scenario.watch) all.Add(new One { of = of });
            Find();
        }

        // By its path in the scene as the file has it: a script may give an object another parent as it goes
        void Find()
        {
            foreach (var one in all)
            {
                if (one.item != null || Ticks > 0 && !one.of.made) continue;
                one.item = one.of.made ? GameObject.Find(one.of.path) : At(one.of.path);
                if (one.item == null || string.IsNullOrEmpty(one.of.script)) continue;
                one.script = one.item.GetComponent(one.of.script);
                one.read = Type(one.of.script + "Read")?.GetMethod("Of");
            }
        }

        static System.Type Type(string name) => System.AppDomain.CurrentDomain.GetAssemblies().Select(a => a.GetType(name)).FirstOrDefault(t => t != null);

        static GameObject At(string path)
        {
            var names = path.Split('/');
            var at = SceneManager.GetActiveScene().GetRootGameObjects().FirstOrDefault(o => o.name == names[0])?.transform;
            for (var i = 1; i < names.Length && at != null; i++) at = at.Find(names[i]);
            return at != null ? at.gameObject : null;
        }

        public void Tick()
        {
            Find();
            Ticks++;
            foreach (var one in all) one.text.Append(Ticks > 1 ? "," : "").Append(Json(Read(one)));
        }

        object Read(One one)
        {
            var item = one.item;
            if (!string.IsNullOrEmpty(one.of.script))
                return one.script != null && one.read != null ? one.read.Invoke(null, new object[] { one.script, one.of.what }) : one.of.kind == "word" ? "gone" : one.of.kind == "flag" ? (object)false : one.of.kind == "count" ? -1 : 9999f;
            switch (one.of.what)
            {
                case "place": return item != null ? item.transform.position : Nowhere;
                case "turn": return item != null ? item.transform.rotation : Quaternion.identity;
                case "size": return item != null ? item.transform.lossyScale : Vector3.zero;
                case "on": return item != null && item.activeInHierarchy;
            }
            return null;
        }

        static string Json(object value)
        {
            switch (value)
            {
                case bool b: return b ? "true" : "false";
                case float f: return Number(f);
                case int or uint or long or byte or short: return System.Convert.ToString(value, CultureInfo.InvariantCulture);
                case double d: return Number((float)d);
                case Vector2 v: return $"[{Number(v.x)},{Number(v.y)}]";
                case Vector3 v: return $"[{Number(v.x)},{Number(v.y)},{Number(v.z)}]";
                case Quaternion q: return $"[{Number(q.x)},{Number(q.y)},{Number(q.z)},{Number(q.w)}]";
                case null: return "null";
            }
            return Quoted(value.ToString());
        }

        static string Number(float f) => float.IsNaN(f) || float.IsInfinity(f) ? "null" : f.ToString("R", CultureInfo.InvariantCulture);

        public static string Quoted(string text)
        {
            var said = new StringBuilder("\"");
            foreach (var c in text)
            {
                if (c == '"' || c == '\\') said.Append('\\').Append(c);
                else if (c < ' ') said.Append("\\u").Append(((int)c).ToString("x4"));
                else said.Append(c);
            }
            return said.Append('"').ToString();
        }

        // "<scenario>": { "<value>": [...] } of each, or { "broken": "<why>" }
        public string Json() => $"{Quoted(scenario.name)}:{{{string.Join(",", all.Select(one => $"{Quoted(one.of.value)}:[{one.text}]"))}}}";

        public static string Broken(Scenario scenario, string why) => $"{Quoted(scenario.name)}:{{\"broken\":{Quoted(why)}}}";

        public static void Write(string file, IEnumerable<string> traces) => File.WriteAllText(file, "{" + string.Join(",\n", traces) + "}");
    }

    // A function of this harness's, called as a part of Unity's frame begins: no object of the scene's
    static class Loops
    {
        public static void First<T>(PlayerLoopSystem.UpdateFunction call)
        {
            var loop = PlayerLoop.GetCurrentPlayerLoop();
            for (var i = 0; i < loop.subSystemList.Length; i++)
            {
                if (loop.subSystemList[i].type != typeof(T)) continue;
                loop.subSystemList[i].subSystemList = new[] { new PlayerLoopSystem { type = typeof(Loops), updateDelegate = call } }.Concat(loop.subSystemList[i].subSystemList).ToArray();
            }
            PlayerLoop.SetPlayerLoop(loop);
        }
    }
}
