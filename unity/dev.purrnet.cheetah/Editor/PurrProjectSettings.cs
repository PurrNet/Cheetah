using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Project-wide simulation settings kept in ProjectSettings/PurrCheetahProject.asset (checked into source
    // control). In a file of its name: Unity reads a saved object of a class back only where its script has the class's
    // name. Not written to disk unless changed and saved in Project Settings > PurrNet Cheetah.
    [FilePath("ProjectSettings/PurrCheetahProject.asset", FilePathAttribute.Location.ProjectFolder)]
    public sealed class PurrProjectSettings : ScriptableSingleton<PurrProjectSettings>
    {
        [Tooltip("PurrNet project public key for matches on PurrLay that don't use a PurrNet transport. Leave empty to use PurrServices' linked key. Without either, Consensus rooms work only in the editor and in a web build published to a temporary link.")]
        public string projectKey = "";

        // What the linked project is called on purrnet.dev (PurrAccount), "" for a key typed in
        [SerializeField] internal string projectName = "";

        // ProjectDefault while nobody picked one, which is Consensus
        [SerializeField] PurrHostingMode hostingMode;

        [Tooltip("PurrLay region for new Consensus rooms, such as france. Leave empty for the region that answers first.")]
        public string region = "";

        [Tooltip("Send anonymous usage data from the editor and from builds of the game: versions, the kind of connection and how many players a match has.")]
        public bool telemetry = true;

        [Tooltip("The key that opens the dev console in Play and in development builds, by its place on a US keyboard. None for no key.")]
        public KeyCode consoleKey = KeyCode.BackQuote;

        /// <summary>Who runs the matches of runners that set no Hosting Mode of their own: Consensus unless another was picked.</summary>
        public PurrHostingMode Hosting
        {
            get => hostingMode == PurrHostingMode.ProjectDefault ? PurrHostingMode.Consensus : hostingMode;
            set => hostingMode = value;
        }

        public void Save()
        {
            Save(true);
        }

        [InitializeOnLoadMethod]
        static void Hook()
        {
            PurrNet.Cheetah.Unity.PurrRunner.FindProjectKey = () => instance.projectKey;
            PurrNet.Cheetah.Unity.PurrRunner.FindHosting = () => (instance.Hosting, instance.region);
            PurrNet.Cheetah.Unity.PurrRunner.FindConsoleKey = () => instance.consoleKey;
        }
    }
}
