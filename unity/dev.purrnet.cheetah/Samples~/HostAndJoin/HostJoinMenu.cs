// A minimal menu with Host, Join, Leave and Copy Invite buttons, an address field and a status line.
// The button methods are plain C#. Session calls run at the start of the next frame. The status line follows PurrRunner's
// State, Room and Message, which say what happened. To act on how one call went, await it:
//     var result = await Session.JoinAsync(code);
//     if (!result.ok) status.text = result.message;
// For who is in the match, add handlers to Session.PlayerJoined and Session.PlayerLeft, or read Session.players.
//
// Copy this scene's Host and Join object into your own scene (a player starts with that scene alone), or add this scene
// to the Scene List and load it with SceneManager.LoadScene("HostAndJoin", LoadSceneMode.Additive).
// Joining a match that's in another scene loads that one. The menu keeps itself through that (Awake), so what was typed
// and the status line stay.

using System;
using System.Runtime.InteropServices;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
// Unity has some of the same names as the simulation's API (like Button and Debug), so this file picks the ones it needs
// instead of `using PurrNet.Cheetah;`.
using Session = PurrNet.Cheetah.Session;

namespace HostAndJoin
{
    public class HostJoinMenu : MonoBehaviour
    {
        public Button host;
        public InputField address;
        public Button join;
        public Button leave;
        public Button invite;
        public Text status;

        static HostJoinMenu kept;

        // Keeps the first menu when another scene takes its scene's place, and drops the new one when its scene is loaded
        // again. A menu under another object can't be kept by itself: it goes and comes back with its scene.
        void Awake()
        {
            if (transform.parent != null) return;
            if (kept != null)
            {
                gameObject.SetActive(false);
                Destroy(gameObject);
                return;
            }
            kept = this;
            DontDestroyOnLoad(gameObject);
        }

        void OnEnable()
        {
            invite.onClick.AddListener(Invite);
            host.onClick.AddListener(Host);
            join.onClick.AddListener(Join);
            leave.onClick.AddListener(Leave);
            // Buttons need an EventSystem, and your own scene may not have one
            if (EventSystem.current == null)
            {
                var events = new GameObject("EventSystem", typeof(EventSystem));
#if ENABLE_INPUT_SYSTEM && HOSTANDJOIN_INPUT_SYSTEM
                // For projects that use the Input System package
                events.AddComponent<UnityEngine.InputSystem.UI.InputSystemUIInputModule>();
#elif ENABLE_LEGACY_INPUT_MANAGER
                events.AddComponent<StandaloneInputModule>();
#else
                Debug.LogWarning("The Host and Join buttons can't be clicked: this project uses the Input System, but its package isn't installed. Add com.unity.inputsystem in the Package Manager.", this);
#endif
                events.transform.SetParent(transform, false);
            }
        }

        // This scene played by itself has nothing to look at: a plain background, where your game has no camera
        void Start()
        {
            if (Camera.allCamerasCount > 0) return;
            var background = new GameObject("Background", typeof(Camera)).GetComponent<Camera>();
            background.clearFlags = CameraClearFlags.SolidColor;
            background.backgroundColor = new Color(0.16f, 0.18f, 0.22f);
            background.cullingMask = 0;
            background.depth = -100;
            background.transform.SetParent(transform, false);
        }

        void OnDisable()
        {
            host.onClick.RemoveListener(Host);
            join.onClick.RemoveListener(Join);
            leave.onClick.RemoveListener(Leave);
            invite.onClick.RemoveListener(Invite);
        }

        // Lets others join this machine's match, through a PurrNet transport in the scene or PurrNet's relay and port.
        // If it's in no match, it starts one that others can join. To play alone, call Session.Start() instead.
        public void Host() => Session.Open(); // With nothing simulated in the scene, this says so in the Console

        // Leaves the current match and joins the one at the typed address. If that fails, the status line says why.
        public void Join()
        {
            var where = address.text.Trim();
            if (where.Length == 0)
            {
                Hint("Type the address shown in the host's menu, then press Join.");
                return;
            }
            hintUntil = 0;
            Session.Join(where);
        }

        // Copies what others need to join this match: in a web build a link that puts them in the room as it opens
        // (?join=, which the page reads by itself), elsewhere the room's code or address to type
        public void Invite()
        {
            var room = PurrRunner.current != null ? PurrRunner.current.room : "";
            if (room.Length == 0) return;
#if UNITY_WEBGL && !UNITY_EDITOR
            HostAndJoinCopy(new Uri(Application.absoluteURL).GetLeftPart(UriPartial.Path) + "?join=" + Uri.EscapeDataString(room));
            Hint("Invite link copied. Send it to your friends.");
#else
            GUIUtility.systemCopyBuffer = room;
            Hint("Room code copied. Others type it here and press Join.");
#endif
        }

#if UNITY_WEBGL && !UNITY_EDITOR
        [DllImport("__Internal")]
        static extern void HostAndJoinCopy(string text); // HostAndJoinInvite.jslib
#endif

        float hintUntil;

        // Shown for three seconds. The line is the session's again after that
        void Hint(string text)
        {
            status.text = text;
            hintUntil = Time.unscaledTime + 3;
        }

        // Leaves the match, or ends it for everyone if this machine hosts it
        public void Leave() => Session.Leave();

        void Update()
        {
            var runner = PurrRunner.current;
            invite.gameObject.SetActive(runner != null && runner.running && runner.room.Length > 0);
            if (Time.unscaledTime < hintUntil) return;
            if (runner == null || !runner.running)
            {
                status.text = "No match to play here. Put this menu in a scene with a simulated object.";
                return;
            }
            var session = runner.status;
            switch (runner.state)
            {
            case PurrSessionState.Connecting:
                status.text = "Joining...";
                break;
            case PurrSessionState.Connected when session.server != 0 && session.open != 0:
                status.text = runner.room.Length > 0 ? "Hosting. Others join with: " + runner.room
                    : runner.message.Length > 0 ? runner.message : "Opening the match..."; // The message: why it has no room
                break;
            case PurrSessionState.Connected when session.server != 0:
                status.text = "Playing alone.";
                break;
            case PurrSessionState.Connected:
                status.text = (runner.room.Length > 0 ? "In the match at " + runner.room : "In the match") + ", " + session.pingMs + " ms.";
                break;
            default:
                var why = (PurrDisconnect)session.reason;
                status.text = runner.message.Length > 0 ? runner.message
                    : why == PurrDisconnect.Left ? "Not in a match. Press Host, or type an address and press Join."
                    : "The match ended: " + why + ".";
                break;
            }
        }
    }
}
