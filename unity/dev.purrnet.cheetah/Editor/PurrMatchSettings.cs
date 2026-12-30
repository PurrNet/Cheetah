using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The API's Prediction, which this assembly doesn't reference, in its order
    enum PurrMatchPrediction { Rollback, Delay, Owned }

    // ...and its LateJoiners
    enum PurrMatchLateJoiners { Checked, AlwaysChecked, NeverChecked }

    // The match's settings, with the values of a game that sets none
    struct PurrMatchValues
    {
        public int maxPlayers, timeout, lateJoinLimit;
        public PurrMatchLateJoiners lateJoiners;
        public bool hostMigration, propagateOwnership;
        public float maxRewind;
        public PurrMatchPrediction prediction;
        public float predictionRange; // 0: everything is predicted
        public bool earlyInputs;
        public string authenticator;  // Its class's full name, "" for none

        public static PurrMatchValues Default => new PurrMatchValues
        {
            maxPlayers = 16, timeout = PurrRunner.DefaultTimeout, lateJoinLimit = PurrRunner.DefaultLateJoinLimit, propagateOwnership = true, earlyInputs = true,
            authenticator = "",
        };

        // Which of them aren't the defaults, as the page calls them
        public List<string> Set()
        {
            var none = Default;
            var set = new List<string>();
            if (maxPlayers != none.maxPlayers) set.Add($"Max players ({maxPlayers})");
            if (timeout != none.timeout) set.Add($"Timeout ({timeout})");
            if (lateJoiners != none.lateJoiners) set.Add($"Late joiners ({ObjectNames.NicifyVariableName(lateJoiners.ToString())})");
            if (lateJoinLimit != none.lateJoinLimit) set.Add($"Late join limit ({lateJoinLimit})");
            if (hostMigration != none.hostMigration) set.Add("Host migration (on)");
            if (propagateOwnership != none.propagateOwnership) set.Add("Propagate ownership (off)");
            if (maxRewind != none.maxRewind) set.Add($"Max rewind ({maxRewind})");
            if (prediction != none.prediction) set.Add($"Prediction ({prediction})");
            if (predictionRange != none.predictionRange) set.Add($"Prediction range ({predictionRange})");
            if (earlyInputs != none.earlyInputs) set.Add("Early inputs (off)");
            if (authenticator != none.authenticator) set.Add($"Authenticator ({PurrMatchSettings.Short(authenticator)})");
            return set;
        }
    }

    // The match's settings of a project whose C# has no `[assembly: Settings(...)]`: Project Settings > PurrNet Cheetah >
    // Match, kept in ProjectSettings/PurrCheetahMatch.asset (checked into source control). purr reads that file itself, by
    // the names of the fields here (compiler/cli/unity_match.inc), so a build server's builds have them too. In a file of
    // its own: a change there builds the game, and one of the package's other settings doesn't. An attribute is all of a
    // game's settings: the page then shows the attribute's.
    [FilePath("ProjectSettings/PurrCheetahMatch.asset", FilePathAttribute.Location.ProjectFolder)]
    sealed class PurrMatchSettings : ScriptableSingleton<PurrMatchSettings>
    {
        internal const string Page = "Project Settings > PurrNet Cheetah > Match";
        const string AttributeName = "PurrNet.Cheetah.SettingsAttribute", ApiName = "PurrNet.Cheetah.Api";

        [SerializeField] int maxPlayers = 16;
        [SerializeField] int timeout = PurrRunner.DefaultTimeout;
        [SerializeField] PurrMatchLateJoiners lateJoiners;
        [SerializeField] int lateJoinLimit = PurrRunner.DefaultLateJoinLimit;
        [SerializeField] bool hostMigration;
        [SerializeField] bool propagateOwnership = true;
        [SerializeField] float maxRewind;
        [SerializeField] PurrMatchPrediction prediction;
        [SerializeField] float predictionRange;
        [SerializeField] bool earlyInputs = true;
        [SerializeField] string authenticator = "";

        static long read = -1;  // When the file `instance` has the values of was written
        static double looked;   // When that was last looked at

        // `instance`, read from the file again where something else wrote it (a pull, a branch): purr reads the file, and a
        // save from here would undo the change. Unity keeps the object over a reload of the scripts, so also after one
        static PurrMatchSettings Current
        {
            get
            {
                var now = EditorApplication.timeSinceStartup;
                if (read >= 0 && now - looked < 1) return instance;
                looked = now;
                var written = Written();
                if (written != read) DestroyImmediate(instance); // `instance` loads the file where there is none
                read = written;
                return instance;
            }
        }

        // The page's own values, whether or not the game goes by them
        internal static PurrMatchValues Own
        {
            get
            {
                var one = Current;
                return new PurrMatchValues
                {
                    maxPlayers = one.maxPlayers, timeout = one.timeout, lateJoiners = one.lateJoiners,
                    lateJoinLimit = one.lateJoinLimit, hostMigration = one.hostMigration,
                    propagateOwnership = one.propagateOwnership, maxRewind = one.maxRewind, prediction = one.prediction,
                    predictionRange = one.predictionRange, earlyInputs = one.earlyInputs, authenticator = one.authenticator ?? "",
                };
            }
            set
            {
                var one = instance;
                one.Take(value);
                one.Save(true);
                read = Written();
                PurrBuild.Changed();
            }
        }

        void Take(PurrMatchValues value)
        {
            maxPlayers = Mathf.Clamp(value.maxPlayers, 1, 65536);
            timeout = Mathf.Clamp(value.timeout, PurrRunner.LeastTimeout, PurrRunner.MostTimeout);
            lateJoiners = value.lateJoiners;
            lateJoinLimit = Mathf.Clamp(value.lateJoinLimit, 1, PurrRunner.MostLateJoinLimit);
            hostMigration = value.hostMigration;
            propagateOwnership = value.propagateOwnership;
            maxRewind = Mathf.Max(0, value.maxRewind);
            prediction = value.prediction;
            predictionRange = Mathf.Max(0, value.predictionRange);
            earlyInputs = value.earlyInputs;
            authenticator = value.authenticator ?? "";
        }

        static long Written() => File.GetLastWriteTimeUtc(GetFilePath()).Ticks;

        [InitializeOnLoadMethod]
        static void Hook()
        {
            // A match asks each frame, and looking at the file makes garbage: playing goes by what it said as play began
            PurrAuthentication.FindProject = () => (Application.isPlaying && read >= 0 ? instance : Current).authenticator ?? "";
            EditorApplication.playModeStateChanged += state =>
            {
                if (state == PlayModeStateChange.ExitingEditMode) _ = Current;
            };
        }

        // ---- The game's [assembly: Settings(...)] ----

        static Dictionary<string, object> code;
        static bool codeRead;

        // The attribute's fields as the project's code has them compiled, by name, or null for a game without one. The
        // attribute is the API's, an assembly this one doesn't reference, and only one that does can have it
        static Dictionary<string, object> Code
        {
            get
            {
                if (codeRead) return code;
                codeRead = true; // (until the scripts load again)
                foreach (var assembly in PurrLoadedAssemblies.All)
                {
                    if (assembly.IsDynamic || !assembly.GetReferencedAssemblies().Any(one => one.Name == ApiName)) continue;
                    foreach (var said in assembly.GetCustomAttributesData())
                    {
                        if (said.AttributeType.FullName != AttributeName) continue;
                        code ??= new Dictionary<string, object>();
                        foreach (var named in said.NamedArguments) code[named.MemberName] = named.TypedValue.Value;
                    }
                }
                return code;
            }
        }

        /// <summary>Whether the game's C# sets the settings, all of them: the page's aren't used then.</summary>
        internal static bool InCode => Code != null;

        /// <summary>The settings the game has: the attribute's, with the defaults of those it leaves out, or the page's.</summary>
        internal static PurrMatchValues Values
        {
            get
            {
                var said = Code;
                if (said == null) return Own;
                var values = PurrMatchValues.Default;
                if (Said(said, "maxPlayers", out int players)) values.maxPlayers = players;
                if (Said(said, "timeout", out int seconds)) values.timeout = seconds;
                if (Said(said, "lateJoiners", out int joins)) values.lateJoiners = (PurrMatchLateJoiners)joins;
                if (Said(said, "lateJoinLimit", out int limit)) values.lateJoinLimit = limit;
                if (Said(said, "hostMigration", out bool migrates)) values.hostMigration = migrates;
                if (Said(said, "propagateOwnership", out bool propagates)) values.propagateOwnership = propagates;
                if (Said(said, "maxRewind", out float rewind)) values.maxRewind = rewind;
                if (Said(said, "prediction", out int which)) values.prediction = (PurrMatchPrediction)which;
                if (Said(said, "predictionRange", out float range)) values.predictionRange = range;
                if (Said(said, "earlyInputs", out bool early)) values.earlyInputs = early;
                if (Said(said, "authenticator", out Type type)) values.authenticator = type.FullName;
                return values;
            }
        }

        static bool Said<T>(Dictionary<string, object> said, string name, out T value)
        {
            value = said.TryGetValue(name, out var one) && one is T its ? its : default;
            return value != null && one is T;
        }

        static PurrPlace place;
        static bool placeRead;

        /// <summary>Where the attribute is written, by the map of what the assembly was lowered to. Unknown for a game without one.</summary>
        internal static PurrPlace Place
        {
            get
            {
                if (placeRead) return place;
                placeRead = true;
                var folder = Path.Combine(PurrSettings.ProjectFolder, PurrCSharp.Folder);
                if (!InCode || !Directory.Exists(folder)) return place;
                foreach (var file in Directory.GetFiles(folder, "*" + PurrCSharp.PurrEnd))
                {
                    var line = 0;
                    foreach (var text in File.ReadLines(file))
                    {
                        line++;
                        if (text != "settings") continue;
                        if (PurrLineMap.Read(file + ".map") is PurrLineMap map && map.Find(line, out var from, out var at, out var column))
                            return place = new PurrPlace { file = from, line = at, column = column };
                        break;
                    }
                }
                return place;
            }
        }

        static string InPlace => Place.Known ? $"[assembly: Settings] in {Place}" : "the game's [assembly: Settings]";

        // ---- Who may join ----

        static Type[] authenticators;

        /// <summary>The project's classes that can be the authenticator, by the rules the attribute's is held to (PCS0596).</summary>
        internal static Type[] Authenticators => authenticators ??= Derived().Where(Fits).OrderBy(type => type.FullName, StringComparer.Ordinal).ToArray();

        static IEnumerable<Type> Derived()
        {
            var from = Type.GetType("PurrNet.Cheetah.MatchAuthenticator, " + ApiName);
            return from == null ? Enumerable.Empty<Type>() : TypeCache.GetTypesDerivedFrom(from);
        }

        static HashSet<string> editors;

        static bool Fits(Type type)
        {
#pragma warning disable CS0618 // Unity 6000.0 has no other
            editors ??= new HashSet<string>(CompilationPipeline.GetAssemblies(AssembliesType.Editor)
#pragma warning restore CS0618
                .Where(one => (one.flags & UnityEditor.Compilation.AssemblyFlags.EditorAssembly) != 0).Select(one => one.name));
            return !type.IsAbstract && !type.ContainsGenericParameters && !editors.Contains(type.Assembly.GetName().Name)
                && type.GetConstructor(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic, null, Type.EmptyTypes, null) != null;
        }

        /// <summary>
        /// The class that checks who joins, or null for none. <paramref name="wrong"/> is why there is none where the page
        /// names one, else null: nothing is built or hosted then, as anyone could join.
        /// </summary>
        internal static Type Authenticator(out string wrong)
        {
            wrong = null;
            var named = Own.authenticator;
            if (InCode)
            {
                if (Said(Code, "authenticator", out Type type)) return type;
                if (named.Length > 0)
                    wrong = $"{Page} has the authenticator {named}, but {InPlace} leaves it out, so anyone could join. " +
                        $"Add authenticator = typeof({Short(named)}) there, or press Clear on that page to let anyone join.";
                return null;
            }
            if (named.Length == 0) return null;
            var found = Authenticators.FirstOrDefault(type => type.FullName == named);
            if (found == null)
            {
                var what = Derived().Any(type => type.FullName == named)
                    ? "can't be used: it must not be abstract, generic or in an editor-only assembly, and needs a constructor without parameters"
                    : "isn't a MatchAuthenticator in the project's scripts";
                wrong = $"The authenticator {named} {what}. Pick another in {Page}, or None to let anyone join.";
            }
            return found;
        }

        /// <summary>The page's authenticator where the game goes by the page, for a player to have (PurrBuilt): "" for none.</summary>
        internal static string PlayersAuthenticator => InCode ? "" : Own.authenticator;

        internal static string Short(string named) => named.Substring(named.LastIndexOfAny(new[] { '.', '+' }) + 1);
    }

    // The Match section of Project Settings > PurrNet Cheetah
    static class PurrMatchPage
    {
        static readonly GUIContent maxPlayers = new GUIContent("Max players", "The most players in a match, from 1 to 65536. Network traffic grows with the square of it. Players need builds with the same value to play together.");
        static readonly GUIContent timeout = new GUIContent("Timeout", "How many seconds a player can go silent before they're dropped from the match, and how long players wait for a silent host. A PurrRunner can override it. On PurrNet, its transport's own timeout is used instead.");
        static readonly GUIContent lateJoiners = new GUIContent("Late joiners", "How a player who joins a Consensus match under way gets its state.\n\nChecked: their machine plays every tick since the start itself, so a cheater can't give them a false one. If that would take longer than the limit, they take a player's copy instead.\n\nAlways Checked: they never take a copy, however long the join takes.\n\nNever Checked: they take a player's copy right away, for the fastest joins.\n\nA PurrRunner can have its own.");
        static readonly GUIContent lateJoinLimit = new GUIContent("Late join limit", "With Checked, how many seconds a joining player's machine may take to play the match from its start. If it would take longer, they take a player's copy of the match instead.");
        static readonly GUIContent hostMigration = new GUIContent("Host migration", "When the host leaves or stops responding, another player's machine takes over the match. It can only restore what that player could see, so leave it off in a game that hides state from players.");
        static readonly GUIContent propagateOwnership = new GUIContent("Propagate ownership", "Giving an object an owner, or taking it away, does the same for its children. Turn it off to give each child its own.");
        static readonly GUIContent maxRewind = new GUIContent("Max rewind", "How many seconds back physics queries can look, for lag compensation. 0 keeps no collider history.");
        static readonly GUIContent prediction = new GUIContent("Prediction", "How clients keep up with the match.\n\nRollback: little or no input delay. A client guesses other players' inputs and runs ticks again when a guess was wrong.\n\nDelay: never guesses, and delays input until it reaches the host in time.\n\nOwned: predicts what this player owns, and shows everything else from the host's confirmed ticks.");
        static readonly GUIContent predictionRange = new GUIContent("Prediction range", "With Rollback, how far from this player's objects a client predicts, in world units. Objects farther away show their last confirmed state. 0 predicts everything.");
        static readonly GUIContent earlyInputs = new GUIContent("Early inputs", "With Rollback, players hear each other's inputs a little before the tick they're for, as they reach the host or the relay. Clients then guess less and other players look more up to date. Turn it off in a game where a changed client that sees an input a moment early would be unfair.");
        static readonly GUIContent authenticator = new GUIContent("Authenticator", "The MatchAuthenticator class that checks who may join a match. None: anyone can join.");

        internal static void Draw()
        {
            var inCode = PurrMatchSettings.InCode;
            if (inCode) InCode();
            else if (EditorApplication.isPlayingOrWillChangePlaymode)
                EditorGUILayout.LabelField("Stop playing to change these.", EditorStyles.wordWrappedMiniLabel);
            var now = PurrMatchSettings.Values;
            EditorGUI.BeginChangeCheck();
            using (new EditorGUI.DisabledScope(inCode || EditorApplication.isPlayingOrWillChangePlaymode)) now = Fields(now);
            if (EditorGUI.EndChangeCheck() && !inCode) PurrMatchSettings.Own = now;
            PurrMatchSettings.Authenticator(out var wrong);
            if (wrong != null) EditorGUILayout.HelpBox(wrong, MessageType.Error);
            if (inCode) Unused();
        }

        static PurrMatchValues Fields(PurrMatchValues now)
        {
            now.maxPlayers = EditorGUILayout.DelayedIntField(maxPlayers, now.maxPlayers);
            now.timeout = EditorGUILayout.DelayedIntField(timeout, now.timeout);
            now.lateJoiners = (PurrMatchLateJoiners)EditorGUILayout.EnumPopup(lateJoiners, now.lateJoiners);
            if (now.lateJoiners == PurrMatchLateJoiners.Checked)
                using (new EditorGUI.IndentLevelScope()) now.lateJoinLimit = EditorGUILayout.DelayedIntField(lateJoinLimit, now.lateJoinLimit);
            now.hostMigration = EditorGUILayout.Toggle(hostMigration, now.hostMigration);
            now.propagateOwnership = EditorGUILayout.Toggle(propagateOwnership, now.propagateOwnership);
            now.maxRewind = EditorGUILayout.DelayedFloatField(maxRewind, now.maxRewind);
            now.prediction = (PurrMatchPrediction)EditorGUILayout.EnumPopup(prediction, now.prediction);
            using (new EditorGUI.DisabledScope(now.prediction != PurrMatchPrediction.Rollback))
            {
                now.predictionRange = EditorGUILayout.DelayedFloatField(predictionRange, now.predictionRange);
                now.earlyInputs = EditorGUILayout.Toggle(earlyInputs, now.earlyInputs);
            }
            now.authenticator = Authenticator(now.authenticator);
            return now;
        }

        // The classes by name, with their namespace where two share one. A class that's gone stays picked, as missing
        static string Authenticator(string named)
        {
            var classes = PurrMatchSettings.Authenticators;
            var names = new List<string> { "None" };
            names.AddRange(classes.Select(type => classes.Count(other => other.Name == type.Name) > 1 ? type.FullName : type.Name));
            var at = named.Length == 0 ? 0 : Array.FindIndex(classes, type => type.FullName == named) + 1;
            if (named.Length > 0 && at == 0)
            {
                at = names.Count;
                names.Add($"{PurrMatchSettings.Short(named)} (missing)");
            }
            var picked = EditorGUILayout.Popup(authenticator, at, names.Select(name => new GUIContent(name)).ToArray());
            return picked == at ? named : picked == 0 ? "" : classes[picked - 1].FullName;
        }

        static void InCode()
        {
            var place = PurrMatchSettings.Place;
            using (new EditorGUILayout.HorizontalScope())
            {
                EditorGUILayout.LabelField("Set in code, which overrides this page:", EditorStyles.wordWrappedMiniLabel, GUILayout.ExpandWidth(false));
                if (!place.Known) GUILayout.Label("[assembly: Settings]", EditorStyles.miniLabel);
                else if (EditorGUILayout.LinkButton(place.ToString())) PurrSchedule.Open(place);
                GUILayout.FlexibleSpace();
            }
        }

        // What the page still has from before the attribute, which does nothing
        static void Unused()
        {
            var own = PurrMatchSettings.Own.Set();
            if (own.Count == 0) return;
            EditorGUILayout.HelpBox($"This page also has {string.Join(", ", own)}, which {(own.Count == 1 ? "does" : "do")} nothing. Set {(own.Count == 1 ? "it" : "them")} in [assembly: Settings], or clear the page.", MessageType.Warning);
            using (new EditorGUI.DisabledScope(EditorApplication.isPlayingOrWillChangePlaymode))
                if (GUILayout.Button(new GUIContent("Clear", "Set this page's own values back to the defaults"), GUILayout.ExpandWidth(false)))
                {
                    PurrMatchSettings.Own = PurrMatchValues.Default;
                    GUIUtility.ExitGUI();
                }
        }
    }
}
