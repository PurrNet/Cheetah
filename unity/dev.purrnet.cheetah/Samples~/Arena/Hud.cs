using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;
// Unity has some of the same names as the simulation's API (like Button and Debug), so this file picks the ones it needs.
using Session = PurrNet.Cheetah.Session;

namespace Arena
{
    // Plain C# on the scene's Canvas: the scores, your health, and the menu to host or join a match.
    // It only reads the match and never changes it.
    public class Hud : MonoBehaviour
    {
        public Text scores;
        public Text health;
        public Text status;
        public Button host;
        public InputField code;
        public Button join;

        void OnEnable()
        {
            host.onClick.AddListener(Host);
            join.onClick.AddListener(Join);
            // Buttons need an EventSystem, with the input module this project uses
            if (EventSystem.current == null)
            {
                var events = new GameObject("EventSystem", typeof(EventSystem));
#if ENABLE_INPUT_SYSTEM && ARENA_INPUT_SYSTEM
                events.AddComponent<UnityEngine.InputSystem.UI.InputSystemUIInputModule>();
#elif ENABLE_LEGACY_INPUT_MANAGER
                events.AddComponent<StandaloneInputModule>();
#endif
                events.transform.SetParent(transform, false);
            }
        }

        void OnDisable()
        {
            host.onClick.RemoveListener(Host);
            join.onClick.RemoveListener(Join);
        }

        // Lets others join this match with the code in the status line
        void Host() => Session.Open();

        // Leaves this match and joins the one with the typed code
        void Join()
        {
            var room = code.text.Trim();
            if (room.Length > 0) Session.Join(room);
        }

        void Update()
        {
            var text = "";
            health.text = "";
#if UNITY_6000_5_OR_NEWER
            var players = FindObjectsByType<Player>();
#else
            var players = FindObjectsByType<Player>(FindObjectsSortMode.None);
#endif
            foreach (var p in players)
            {
                text += $"Player {p.color + 1}: {p.score}\n";
                if (p.isOwner) health.text = $"You are player {p.color + 1}. Health: {p.health}";
            }
            scores.text = text;
            status.text = Status();
        }

        static string Status()
        {
            var runner = PurrRunner.current;
            if (runner == null || !runner.running) return "";
            var session = runner.status;
            switch (runner.state)
            {
            case PurrSessionState.Connecting:
                return "Joining...";
            case PurrSessionState.Connected when session.server != 0 && session.open != 0:
                return runner.room.Length > 0 ? "Hosting. Others join with: " + runner.room
                    : runner.message.Length > 0 ? runner.message : "Opening the match..."; // The message: why it has no room
            case PurrSessionState.Connected when session.server != 0:
                return "Playing alone. Host to let others in.";
            case PurrSessionState.Connected:
                return (runner.room.Length > 0 ? "In the match at " + runner.room : "In the match") + ", " + session.pingMs + " ms.";
            default:
                return runner.message;
            }
        }
    }
}
