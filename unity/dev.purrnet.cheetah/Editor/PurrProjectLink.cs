using System;
using System.Threading.Tasks;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    /// <summary>
    /// The PurrNet project this game's rooms belong to, for editor scripts and command lines: what the buttons in Project
    /// Settings > PurrNet Cheetah do. Built games open and join rooms only with one linked.
    /// </summary>
    public static class PurrProjectLink
    {
        /// <summary>The linked project's public key, "" for none.</summary>
        public static string PublicKey => PurrProjectSettings.instance.projectKey ?? "";

        /// <summary>The linked project's name, "" for none or for one linked by its key alone.</summary>
        public static string Name => PurrProjectSettings.instance.projectName ?? "";

        /// <summary>Whether this editor is signed in to purrnet.dev, which <see cref="CreateAsync"/> needs.</summary>
        public static bool SignedIn => PurrAccount.HasAccount;

        /// <summary>Links the project whose public key this is. Needs no sign-in and asks purrnet.dev nothing.</summary>
        /// <exception cref="ArgumentException">It isn't a project's public key.</exception>
        public static void Use(string publicKey, string name = "")
        {
            publicKey = publicKey?.Trim();
            if (!PurrConsensusRegistration.IsProject(publicKey))
                throw new ArgumentException("This isn't a PurrNet project's public key. Copy it from the project's API keys page on purrnet.dev: it starts with pk_pub_, with 64 characters after that.", nameof(publicKey));
            PurrAccount.Use(new PurrAccount.Project { publicKey = publicKey, name = name });
        }

        /// <summary>
        /// Makes a free project on purrnet.dev and links it, and returns its public key. Where one is linked already,
        /// returns that one's and makes none. Opens no browser: sign in first, in Project Settings > PurrNet Cheetah.
        /// </summary>
        /// <param name="name">What to call it: the game's name when it's left out.</param>
        /// <exception cref="InvalidOperationException">Nobody is signed in, or purrnet.dev refused. The message says why.</exception>
        public static async Task<string> CreateAsync(string name = null)
        {
            if (PublicKey.Length > 0) return PublicKey;
            if (!SignedIn) throw new InvalidOperationException("Nobody is signed in to purrnet.dev in this editor. Press Sign In & Link Free Project in Project Settings > PurrNet Cheetah once, or link a project you have with PurrProjectLink.Use(publicKey).");
            if (PurrAccount.Busy != null) throw new InvalidOperationException("Another request to purrnet.dev is still going: " + PurrAccount.Busy);
            await PurrAccount.Make(name);
            return PublicKey.Length > 0 ? PublicKey : throw new InvalidOperationException(PurrAccount.Problem ?? "purrnet.dev gave no project. Try again in a moment.");
        }

        /// <summary>Forgets the linked project here. It stays on purrnet.dev.</summary>
        public static void Unlink() => PurrAccount.Unlink();

        /// <summary>For -executeMethod, without -quit: links the project of -purrProject
        /// &lt;public key&gt;, or makes a free one, and ends the editor with 0, or 1 and why.</summary>
        public static async void Batch()
        {
            try
            {
                var words = Environment.GetCommandLineArgs();
                var at = Array.IndexOf(words, "-purrProject");
                if (at >= 0) Use(at + 1 < words.Length ? words[at + 1] : null);
                else await CreateAsync();
                Debug.Log("PurrNet project linked: " + PublicKey);
                EditorApplication.Exit(0);
            }
            catch (Exception e) when (e is ArgumentException || e is InvalidOperationException)
            {
                Debug.LogError("Purr: " + e.Message);
                EditorApplication.Exit(1);
            }
        }
    }
}
