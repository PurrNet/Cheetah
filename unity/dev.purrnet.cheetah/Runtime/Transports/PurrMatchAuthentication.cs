using System;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using PurrNet.Authentication;
using PurrNet.Packing;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    /// <summary>Tells a refused player why. Public because PurrNet only serializes public types.</summary>
    public struct PurrMatchDenial : IPackedAuto
    {
        public StringUTF8 message; // PurrNet packs a string a byte for each character, which loses “ and é
    }

    /// <summary>
    /// The game's authenticator (<c>[assembly: Settings(authenticator = ...)]</c>, or Project Settings') on PurrNet's connection, so a
    /// player gets its PlayerID once its check accepted it. The package puts one on every NetworkManager that has no
    /// authenticator of its own, before it starts. The player's cookie in PurrNet is its account's SHA-256, which is
    /// what Purr's own networks keep of it: the same account gets the same PlayerID back. <c>onDeniedByServer</c> says why this machine was turned away, as the runner's
    /// Message does.
    /// </summary>
    [AddComponentMenu("")] // The package adds it
    public sealed class PurrMatchAuthentication : AuthenticationBehaviour<string, PurrMatchDenial>
    {
        const float Patience = 30; // PURR_GATE_SECONDS: as long as a check on Purr's own network has

        // A NetworkManager starts by itself in its Start, which is after its scene was loaded
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
        static void Hook()
        {
            // Whether the game has a check is asked of each scene: a player knows its Project Settings from its first (PurrBuilt)
            SceneManager.sceneLoaded -= Loaded;
            SceneManager.sceneLoaded += Loaded;
        }

        static void Loaded(Scene scene, LoadSceneMode mode)
        {
            if (PurrAuthentication.Named == null) return;
            foreach (var root in scene.GetRootGameObjects())
            {
                foreach (var manager in root.GetComponentsInChildren<NetworkManager>(true)) Give(manager);
            }
        }

        internal static void Give(NetworkManager manager)
        {
            if (manager == null || manager.authenticator != null || !manager.isOffline || PurrAuthentication.Named == null) return;
            var ours = manager.gameObject.AddComponent<PurrMatchAuthentication>();
            ours.hideFlags = HideFlags.DontSave;
            ours.timeout = Patience;
            manager.authenticator = ours;
        }

        protected override async Task<AuthenticationRequest<string>> GetClientPayload()
        {
            try
            {
                return new AuthenticationRequest<string>(Convert.ToBase64String(await PurrAuthentication.Prove()));
            }
            catch (Exception e)
            {
                // PurrNet would wait for what never comes: this machine's join ends here, with why
                if (this != null && TryGetComponent<NetworkManager>(out var manager)) manager.StopClient();
                Say(string.IsNullOrEmpty(e.Message) ? e.GetType().Name : e.Message);
                throw;
            }
        }

        protected override async Task<AuthenticationResponse<PurrMatchDenial>> ValidateClientPayload(Connection conn, string payload)
        {
            try
            {
                var (account, message) = await PurrAuthentication.Check(Convert.FromBase64String(payload ?? ""));
                return !string.IsNullOrEmpty(account) ? AuthenticationResponse<PurrMatchDenial>.Accept(Cookie(account)) : Deny(message);
            }
            catch (Exception e)
            {
                Debug.LogException(e, this);
                // As a match on purr's own networks says it (purr_embed_check_answer): this one's connection is PurrNet's
                return Deny("The host couldn't check this player. Try again.");
            }
        }

        // PurrNet may tell every machine a player's cookie, a byte for each character: the account itself stays here, and
        // two that differ in a letter PurrNet can't pack stay two players
        static string Cookie(string account)
        {
            using var sha = SHA256.Create();
            return Convert.ToBase64String(sha.ComputeHash(Encoding.UTF8.GetBytes(account)));
        }

        static AuthenticationResponse<PurrMatchDenial> Deny(string message)
        {
            return AuthenticationResponse<PurrMatchDenial>.Deny(new PurrMatchDenial { message = message ?? "" });
        }

        protected override void OnDeniedByServer(DenialKind kind, PurrMatchDenial? reason)
        {
            if (kind != DenialKind.AuthenticatorRejected) return;
            string message = reason?.message.value;
            Say(string.IsNullOrEmpty(message) ? "The server didn't accept this player." : message);
        }

        static void Say(string message) => PurrRunner.TurnedAway(message);

        protected override void UnAuthenticateClient(Connection conn)
        {
        }
    }
}
