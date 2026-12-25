// A ScriptableObject asset the game's data rows were baked from, changed while the game plays (in the Inspector, or by
// an editor script through Unity's undo): the match plays on with the values the game was built with, which the
// Console says once an asset for each Play, with what to do to have the change in. The game is built with the change
// once the asset is saved (PurrChanges), and the match takes that build in as it plays, as a saved prefab's.

using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    [InitializeOnLoad]
    static class PurrDataEdits
    {
        // The assets said of in this Play, and those looked at that are no row: each is asked about once
        static readonly HashSet<ScriptableObject> seen = new HashSet<ScriptableObject>();

        // How many were said, for the tests
        internal static int Said;

        static PurrDataEdits()
        {
            Undo.postprocessModifications += Modified;
            EditorApplication.playModeStateChanged += change =>
            {
                if (change == PlayModeStateChange.EnteredPlayMode) seen.Clear();
            };
        }

        static UndoPropertyModification[] Modified(UndoPropertyModification[] modifications)
        {
            if (!EditorApplication.isPlaying) return modifications;
            var runner = PurrRunner.current;
            if (ReferenceEquals(runner, null) || runner.map.data.Length == 0) return modifications;
            foreach (var modification in modifications)
            {
                var asset = modification.currentValue?.target as ScriptableObject;
                if (asset == null || !seen.Add(asset) || !EditorUtility.IsPersistent(asset)) continue;
                if (!AssetDatabase.TryGetGUIDAndLocalFileIdentifier(asset, out var guid, out long file)) continue;
                var data = runner.map.DataOf(asset.GetType().FullName);
                if (data?.rows == null) continue;
                foreach (var row in data.rows)
                {
                    if (row == null || row.guid != guid || row.file != file) continue;
                    Said++;
                    var when = PurrSettings.instance.buildWhilePlaying
                        ? "now"
                        : "when Play ends (turn on Build while playing in Project Settings > PurrNet Cheetah to build it now)";
                    Debug.LogWarning($"purr: {asset.name} ({asset.GetType().Name}) changed, but the match keeps the values the game was built with. Save the project (File > Save Project) to build the change in {when}.", asset);
                    break;
                }
            }
            return modifications;
        }
    }
}
