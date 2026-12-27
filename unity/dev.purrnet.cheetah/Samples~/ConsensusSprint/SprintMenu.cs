using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;

namespace ConsensusSprint
{
    // Plain Unity UI. Only SprintRace can change the score.
    public class SprintMenu : MonoBehaviour
    {
        public NetworkManager manager;
        public PurrTransport transport;
        public SprintRace race;
        public InputField room;
        public Button create, join, sprint, leave;
        public Text status, blueScore, goldScore;
        public Image blueProgress, goldProgress;
        public string Result { get; private set; } = "";

        void Awake()
        {
#if !SPRINT_HAS_CONSENSUS
            // Earlier transports would start a player server on Create.
            status.text = "Consensus Sprint needs PurrNet 1.27.0-beta.13 or newer. Update PurrNet in Package Manager.";
            room.interactable = create.interactable = join.interactable = sprint.interactable = leave.interactable = false;
            enabled = false;
#else
            room.text = System.Guid.NewGuid().ToString("N").Substring(0, 8);
            create.onClick.AddListener(Create);
            join.onClick.AddListener(Join);
            sprint.onClick.AddListener(Sprint);
            leave.onClick.AddListener(Leave);

            if (EventSystem.current != null) return;
            var events = new GameObject("EventSystem", typeof(EventSystem));
#if ENABLE_INPUT_SYSTEM && SPRINT_INPUT_SYSTEM
            events.AddComponent<UnityEngine.InputSystem.UI.InputSystemUIInputModule>();
#elif ENABLE_LEGACY_INPUT_MANAGER
            events.AddComponent<StandaloneInputModule>();
#endif
#endif
        }

        public void Create()
        {
            Result = "";
            transport.roomName = room.text.Trim();
            manager.StartHost();
        }

        public void Join()
        {
            Result = "";
            transport.roomName = room.text.Trim();
            manager.StartClient();
        }

        public void Leave() => manager.StopClient();
        public void Sprint() => race.Step();

        // The runner releases its views after the final tick. Keep the final score on this canvas.
        public static void ShowResult(int blue, int gold)
        {
            var menu = FindAnyObjectByType<SprintMenu>();
            if (menu == null) return;
            Draw(blue, menu.blueScore, menu.blueProgress);
            Draw(gold, menu.goldScore, menu.goldProgress);
            menu.Result = blue == SprintRace.FinishLine ? "Blue wins!" : "Gold wins!";
            menu.status.text = menu.Result + " Choose a new room to play again.";
        }

        void Update()
        {
            bool idle = manager.clientState == ConnectionState.Disconnected;
            bool playing = manager.isClient && race != null;
            bool ready = playing && race.blueHere && race.goldHere;
            bool full = playing && race.gold != default && race.gold != manager.localPlayer && race.blue != manager.localPlayer;
            room.interactable = idle;
            create.interactable = join.interactable = idle && !string.IsNullOrWhiteSpace(room.text);
            sprint.interactable = ready && !full && Result.Length == 0;
            leave.interactable = !idle;

            if (Result.Length > 0) return;
            Draw(playing ? race.blueSteps : 0, blueScore, blueProgress);
            Draw(playing ? race.goldSteps : 0, goldScore, goldProgress);
            if (playing)
            {
                if (full)
                    status.text = "This race already has two players. You can watch, or leave and create your own.";
                else if (race.blue == manager.localPlayer)
                    status.text = ready ? "Blue lane. Tap Sprint!" : "Blue lane. Waiting for the other player.";
                else
                    status.text = ready ? "Gold lane. Tap Sprint!" : "Gold lane. Waiting for the other player.";
            }
            else if (!idle) status.text = "Connecting...";
            else
            {
                var runner = PurrRunner.current;
                string message = runner != null ? runner.message : null;
                status.text = string.IsNullOrEmpty(message) ? "Create a room or enter a friend's code to join." : message;
            }
        }

        static void Draw(int steps, Text score, Image progress)
        {
            float fraction = (float)steps / SprintRace.FinishLine;
            if (progress.rectTransform.localScale.x == fraction) return;
            progress.rectTransform.localScale = new Vector3(fraction, 1, 1);
            score.text = steps + " / " + SprintRace.FinishLine;
        }
    }
}
