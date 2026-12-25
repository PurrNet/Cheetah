using System;
using UnityEditor;
using UnityEngine;

// An empty project whose only added package is Cheetah, open in the editor (unity/tests/guide.mjs): it ends by itself
// with 0 once simulated classes can be written in it, and with 3 where that never comes
[InitializeOnLoad]
public static class Installed
{
    static Installed()
    {
        if (Environment.GetEnvironmentVariable("GUIDE_INSTALL") != "1") return;
        if (SessionState.GetFloat("began", -1) < 0) SessionState.SetFloat("began", (float)EditorApplication.timeSinceStartup);
        EditorApplication.update += Look;
    }

    static void Look()
    {
        if (EditorApplication.isCompiling || EditorApplication.isUpdating) return;
        if (Type.GetType("PurrNet.Cheetah.SimulatedIdentity, PurrNet.Cheetah.Api") != null)
        {
            bool integrated = Environment.GetEnvironmentVariable("GUIDE_PURRNET") == "1";
            var player = new PurrNet.PlayerID(42, false);
            var expected = integrated ? "PurrNet.Runtime" : "PurrNet.Cheetah.Runtime";
            var adapter = Type.GetType("PurrNet.Cheetah.Unity.PurrManagerNetwork, PurrNet.Cheetah.Transports");
            if (player.id.value != 42 || player.isServer || player == default ||
                typeof(PurrNet.PlayerID).Assembly.GetName().Name != expected || (adapter != null) != integrated)
            {
                Debug.LogError("Unexpected PlayerID or NetworkManager adapter for " + expected);
                EditorApplication.Exit(4);
                return;
            }
            Debug.Log("[measured] installed from one URL, " + (EditorApplication.timeSinceStartup - SessionState.GetFloat("began", 0)).ToString("F0") + " s after the project opened");
            EditorApplication.Exit(0);
        }
        else if (EditorApplication.timeSinceStartup - SessionState.GetFloat("began", 0) > 300) EditorApplication.Exit(3);
    }
}
