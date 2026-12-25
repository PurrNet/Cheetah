// The first opening of online.mjs's project: the package has come to it and nothing is simulated yet
using System;
using PurrNet.Cheetah.Editor;
using UnityEditor;

public static class Opened
{
    public static void Look()
    {
        var settings = PurrProjectSettings.instance;
        if (settings.projectKey != "") throw new InvalidOperationException("A new project has a project linked");
        if (settings.Hosting != PurrNet.Cheetah.Unity.PurrHostingMode.Consensus) throw new InvalidOperationException("A new project isn't Consensus");
        Console.WriteLine("[measured] a new project's Hosting Mode: " + settings.Hosting);
    }
}
