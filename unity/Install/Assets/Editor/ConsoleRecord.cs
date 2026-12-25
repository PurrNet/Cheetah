using System.IO;
using UnityEditor;
using UnityEngine;

// What the Console would show that isn't a plain line, kept in install-console.txt beside Assets, a line each with
// its kind first: the run (unity/tests/install.mjs) fails on an error there, as someone who had just added the
// package would stop at one.
[InitializeOnLoad]
static class ConsoleRecord
{
    static readonly object held = new object();

    static ConsoleRecord()
    {
        Application.logMessageReceivedThreaded += Heard;
    }

    static void Heard(string message, string stack, LogType kind)
    {
        if (kind == LogType.Log) return;
        lock (held)
        {
            File.AppendAllText("install-console.txt", kind + "\t" + message.Replace("\r", "").Replace("\n", " | ") + "\n");
        }
    }
}
