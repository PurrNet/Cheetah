using PurrNet;
using PurrNet.Cheetah;

// Settings apply to the entire game. Import this sample in a fresh project.
[assembly: Settings(maxPlayers = 2)]

namespace ConsensusSprint
{
    // One instance in the scene. Both clients run these same methods.
    public partial class SprintRace : SimulatedIdentity
    {
        public const int FinishLine = 10;
        public PlayerID blue, gold;
        public bool blueHere, goldHere;
        public int blueSteps, goldSteps;

        [On<Events.PlayerJoined>]
        void Joined(Events.PlayerJoined e)
        {
            if (blue == default || blue == e.player)
            {
                blue = e.player;
                blueHere = true;
            }
            else
            {
                gold = e.player;
                goldHere = true;
            }
        }

        // Retain the lanes and scores. A returning player has the same ID.
        [On<Events.PlayerLeft>]
        void Left(Events.PlayerLeft e)
        {
            if (e.player == blue) blueHere = false;
            if (e.player == gold) goldHere = false;
        }

        [Command]
        public void Step([Sender] PlayerID sender = default)
        {
            // The clock starts with the creator. Wait for both runners before scoring.
            if (!blueHere || !goldHere || blueSteps >= FinishLine || goldSteps >= FinishLine) return;
            if (sender == blue) blueSteps++;
            else if (sender == gold) goldSteps++;

            if (blueSteps == FinishLine || goldSteps == FinishLine)
            {
                // Predictions can roll back. Announce the winner only on the closed tick.
                View(verified: true, () => SprintMenu.ShowResult(blueSteps, goldSteps));
                Match.Finish();
            }
        }
    }
}
