// What the package tells purrnet.dev of a project and its matches, and when it says nothing.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Threading.Tasks;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class TelemetryTests
    {
        const string Id = "11111111-2222-3333-4444-555555555555";
        readonly List<string> sent = new List<string>();
        Func<(bool, string, string)> project;
        Func<bool> allowed;
        Action<string> send;
        string installation;

        [SetUp]
        public void Keep()
        {
            (project, allowed, send) = (PurrTelemetry.FindProject, PurrTelemetry.Allowed, PurrTelemetry.Send);
            installation = PlayerPrefs.GetString("PurrNet_InstallId", "");
            PlayerPrefs.SetString("PurrNet_InstallId", Id);
            sent.Clear();
            PurrTelemetry.Send = sent.Add;
            PurrTelemetry.Allowed = () => true;
            PurrTelemetry.FindProject = () => (true, "0.57.0", "abc");
        }

        [TearDown]
        public void PutBack()
        {
            (PurrTelemetry.FindProject, PurrTelemetry.Allowed, PurrTelemetry.Send) = (project, allowed, send);
            if (installation.Length > 0) PlayerPrefs.SetString("PurrNet_InstallId", installation);
            else PlayerPrefs.DeleteKey("PurrNet_InstallId");
        }

        [Test]
        public void AMatchIsSaidWithNothingElseInIt()
        {
            PurrTelemetry.SendConnection("PurrLay", 3);
            CollectionAssert.AreEqual(new[]
            {
                "{\"installation_id\":\"" + Id + "\",\"event_type\":\"cheetah_connection\",\"source\":\"editor\",\"project_id\":\"abc\"," +
                "\"metadata\":{\"cheetah_version\":\"0.57.0\",\"transport\":\"PurrLay\",\"player_count\":3}}",
            }, sent);
        }

        [Test]
        public void AnOpenedProjectIsSaidWithItsVersions()
        {
            PurrTelemetry.SendStarted();
            Assert.AreEqual(1, sent.Count);
            StringAssert.Contains("\"event_type\":\"cheetah_project_start\"", sent[0]);
            StringAssert.Contains("\"cheetah_version\":\"0.57.0\",\"unity_version\":\"" + Application.unityVersion + "\",\"os\":\"", sent[0]);
            StringAssert.DoesNotContain(Application.productName, sent[0]);
        }

        [Test]
        public void NothingIsSaidWhereItIsOff()
        {
            PurrTelemetry.FindProject = () => (false, "0.57.0", "abc");
            PurrTelemetry.SendConnection("PurrLay", 2);
            PurrTelemetry.FindProject = () => (true, "0.57.0", "abc");
            PurrTelemetry.Allowed = () => false;
            PurrTelemetry.SendConnection("PurrLay", 2);
            PurrTelemetry.SendStarted();
            Assert.IsEmpty(sent);
            Assert.IsFalse(allowed(), "a batch run, as this one, sends nothing");
            Assert.IsFalse(PurrTelemetry.MaySend(true, null));
            Assert.IsFalse(PurrTelemetry.MaySend(false, "True"));
            Assert.IsTrue(PurrTelemetry.MaySend(false, null));
        }

        [UnityTest]
        public IEnumerator TheWebsiteIsPostedTheJson()
        {
            var endpoint = PurrTelemetry.Endpoint;
            using var site = new HttpListener();
            var probe = new System.Net.Sockets.TcpListener(IPAddress.Loopback, 0);
            probe.Start();
            var address = $"http://127.0.0.1:{((IPEndPoint)probe.LocalEndpoint).Port}/";
            probe.Stop();
            site.Prefixes.Add(address);
            site.Start();
            var asked = Task.Run(() =>
            {
                var context = site.GetContext();
                var body = new StreamReader(context.Request.InputStream).ReadToEnd();
                context.Response.Close();
                return $"{context.Request.HttpMethod} {context.Request.ContentType} {body}";
            });
            try
            {
                PurrTelemetry.Endpoint = address;
                PurrTelemetry.Send = send;
                PurrTelemetry.SendConnection("Direct", 2);
                var started = Time.realtimeSinceStartup;
                while (!asked.IsCompleted && Time.realtimeSinceStartup - started < 10) yield return null;
                Assert.IsTrue(asked.IsCompleted, "nothing was sent");
                StringAssert.StartsWith("POST application/json {\"installation_id\":\"" + Id + "\"", asked.Result);
                StringAssert.EndsWith("\"player_count\":2}}", asked.Result);
            }
            finally
            {
                PurrTelemetry.Endpoint = endpoint;
            }
        }

        [Test]
        public void AFailureIsNeverTheGames()
        {
            PurrTelemetry.Send = _ => throw new InvalidOperationException("no network");
            Assert.DoesNotThrow(() => PurrTelemetry.SendConnection("Direct", 2));
        }

        [Test]
        public void AMatchIsCountedByWhatCarriesIt()
        {
            Assert.AreEqual("Consensus", PurrTelemetry.TransportOf(null, 2, false, 1, "ABCDEF"));
            Assert.AreEqual("PurrLay", PurrTelemetry.TransportOf(null, 0, true, 1, "ABCDEF"));
            Assert.AreEqual("PurrLay", PurrTelemetry.TransportOf(null, 0, false, 2, "ABCDEF"));
            Assert.AreEqual("Direct", PurrTelemetry.TransportOf(null, 0, false, 2, ""));
            Assert.AreEqual("Direct", PurrTelemetry.TransportOf(null, 0, false, 2, "play.example.com:5001/1"));
            Assert.AreEqual("Direct", PurrTelemetry.TransportOf(null, 0, true, 2, ""));
            Assert.IsNull(PurrTelemetry.TransportOf(null, 0, true, 1, ""), "one played alone");
            Assert.IsNull(PurrTelemetry.TransportOf(null, 0, false, 0, ""), "one just left");
        }

        // The value is Lion's own for this project id (PurrNetTelemetryEditor.InitProjectId)
        [Test]
        public void TheProjectHasTheIdLionGivesIt()
        {
            Assert.AreEqual("3eb1bd439947eb762998e566ccc2e099c791118b2f40579cc4f7da2b5061b7f9",
                PurrTelemetryEditor.ProjectOf(new[] { "PlayerSettings:", "  productGUID: 0123456789abcdef0123456789abcdef", "  other: 1" }));
            Assert.AreEqual("", PurrTelemetryEditor.ProjectOf(new[] { "PlayerSettings:" }));
            Assert.AreEqual(64, PurrTelemetryEditor.Project.Length);
        }
    }
}
