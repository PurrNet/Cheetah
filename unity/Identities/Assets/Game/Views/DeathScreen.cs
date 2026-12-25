using UnityEngine;

namespace Views
{
    // Plain C# the Brawler's confirmed View opens (Brawler.cs), which counts its opens for the test. A MonoBehaviour in
    // a file of its own name, as Unity asks of one a scene holds.
    public class DeathScreen : MonoBehaviour
    {
        public int opened;

        public void Open()
        {
            opened++;
            gameObject.SetActive(true);
        }
    }
}
