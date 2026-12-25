using System.Collections;
using System.Reflection;
using NUnit.Framework;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public class CameraWarningTests
    {
        [UnityTest]
        public IEnumerator WarnOnlyForConsecutiveMissingFrames()
        {
            // Other scenes in this Play session can already have spent the warning.
            var reset = typeof(ScreenSampling).GetMethod("StartOver", BindingFlags.Static | BindingFlags.NonPublic);
            reset.Invoke(null, null);
            int warnings = 0;
            void Count(string message, string stack, LogType type)
            {
                if (type == LogType.Warning && message.Contains("Camera.main")) warnings++;
            }

            Application.logMessageReceived += Count;
            try
            {
                ScreenSampling.NoCamera();
                ScreenSampling.NoCamera(); // Another assembly samples in the same frame.
                Assert.AreEqual(0, warnings);
                yield return null;
                // With a camera the generated sampler makes no call.
                yield return null;
                ScreenSampling.NoCamera();
                Assert.AreEqual(0, warnings);
                yield return null;
                ScreenSampling.NoCamera();
                Assert.AreEqual(1, warnings);
                yield return null;
                ScreenSampling.NoCamera();
                Assert.AreEqual(1, warnings);
            }
            finally
            {
                Application.logMessageReceived -= Count;
                reset.Invoke(null, null);
            }
        }
    }
}
