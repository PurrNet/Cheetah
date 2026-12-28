// Linking a PurrNet project from an editor script (PurrProjectLink), with a purrnet.dev of the test's own on this machine.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Text;
using System.Threading.Tasks;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class ProjectLinkTests
    {
        static readonly string Key = "pk_pub_" + new string('a', 64), Account = "pk_" + new string('b', 64);

        readonly List<string> asked = new List<string>();
        HttpListener site;
        int status;
        string answer, key, name;

        [SetUp]
        public void Begin()
        {
            if (!Application.isBatchMode) Assert.Ignore("Only a batch run has a purrnet.dev and a sign-in of its own");
            (key, name) = (PurrProjectLink.PublicKey, PurrProjectLink.Name);
            var probe = new System.Net.Sockets.TcpListener(IPAddress.Loopback, 0);
            probe.Start();
            var port = ((IPEndPoint)probe.LocalEndpoint).Port;
            probe.Stop();
            site = new HttpListener();
            site.Prefixes.Add($"http://127.0.0.1:{port}/");
            site.Start();
            asked.Clear();
            Environment.SetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT", Key);
            Environment.SetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY", port.ToString());
            PurrConsensusRegistration.Account = Account;
            PurrProjectLink.Unlink();
            _ = Task.Run(Answer);
        }

        void Answer()
        {
            try
            {
                while (true)
                {
                    var context = site.GetContext();
                    asked.Add($"{context.Request.HttpMethod} {context.Request.RawUrl} {context.Request.Headers["Authorization"]} {new StreamReader(context.Request.InputStream).ReadToEnd()}");
                    var bytes = Encoding.UTF8.GetBytes(answer);
                    context.Response.StatusCode = status;
                    context.Response.OutputStream.Write(bytes, 0, bytes.Length);
                    context.Response.Close();
                }
            }
            catch (Exception e) when (e is HttpListenerException || e is ObjectDisposedException || e is InvalidOperationException)
            {
                // Closed
            }
        }

        [TearDown]
        public void End()
        {
            if (site == null) return;
            site.Close();
            site = null;
            PurrConsensusRegistration.Account = "";
            Environment.SetEnvironmentVariable("PURR_CONSENSUS_TEST_PROJECT", null);
            Environment.SetEnvironmentVariable("PURR_CONSENSUS_TEST_REGISTRY", null);
            PurrProjectLink.Unlink();
            if (PurrConsensusRegistration.IsProject(key)) PurrProjectLink.Use(key, name);
        }

        static IEnumerator Until(Task task)
        {
            var started = Time.realtimeSinceStartup;
            while (!task.IsCompleted && Time.realtimeSinceStartup - started < 20) yield return null;
            Assert.IsTrue(task.IsCompleted, "no answer in 20 seconds");
        }

        [UnityTest]
        public IEnumerator AFreeProjectIsMadeAndLinkedOnce()
        {
            (status, answer) = (200, "{\"project\":{\"id\":\"1\",\"name\":\"Slipway\",\"publicKey\":\"" + Key + "\"}}");
            var made = PurrProjectLink.CreateAsync("Slipway");
            yield return Until(made);
            Assert.AreEqual(Key, made.Result);
            Assert.AreEqual("Slipway", PurrProjectLink.Name);
            CollectionAssert.AreEqual(new[] { $"POST /api/projects Bearer {Account} {{\"name\":\"Slipway\"}}" }, asked);
            var again = PurrProjectLink.CreateAsync();
            yield return Until(again);
            Assert.AreEqual(Key, again.Result);
            Assert.AreEqual(1, asked.Count, "a linked game makes no second project");
        }

        [UnityTest]
        public IEnumerator ARefusalIsSaidInItsOwnWords()
        {
            (status, answer) = (403, "{\"error\":\"You have used your 1 free projects\"}");
            var made = PurrProjectLink.CreateAsync();
            yield return Until(made);
            StringAssert.Contains("You have used your 1 free projects", made.Exception.InnerException.Message);
            Assert.IsInstanceOf<InvalidOperationException>(made.Exception.InnerException);
            Assert.AreEqual("", PurrProjectLink.PublicKey);
        }

        [UnityTest]
        public IEnumerator WithNobodySignedInItSaysWhatToDo()
        {
            PurrConsensusRegistration.Account = "";
            var made = PurrProjectLink.CreateAsync();
            yield return Until(made);
            StringAssert.Contains("Sign In & Link Free Project", made.Exception.InnerException.Message);
            Assert.IsEmpty(asked);
        }

        [Test]
        public void AKeyLinksItsProjectAndAnythingElseIsRefused()
        {
            PurrProjectLink.Use(" " + Key + "\n", "Mine");
            Assert.AreEqual(Key, PurrProjectLink.PublicKey);
            Assert.AreEqual("Mine", PurrProjectLink.Name);
            foreach (var wrong in new[] { null, "", "pk_pub_short", Account, "sk_" + new string('a', 64) })
                StringAssert.Contains("pk_pub_", Assert.Throws<ArgumentException>(() => PurrProjectLink.Use(wrong)).Message);
            Assert.AreEqual(Key, PurrProjectLink.PublicKey, "a refused key changes nothing");
            Assert.IsEmpty(asked);
            PurrProjectLink.Unlink();
            Assert.AreEqual("", PurrProjectLink.PublicKey);
        }
    }
}
