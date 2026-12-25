using UnityEngine;
using PurrNet.Cheetah;

namespace Identities
{
    // Plain C#: subscribes to the Bell's `Rang` as a HUD does (Bell.cs; the Bells scene), and hears each ring on this
    // machine as the raise's shown line plays, handed the count the raise was.
    public class BellHud : MonoBehaviour
    {
        public Bell bell;
        public int heard;
        public int last;

        public float fov;
        [Dev, Command, Local] void SetFov(float degrees) => fov = degrees;
        [Dev, Command, Local] static string EchoHud(string title, bool enabled) => enabled ? title : "off";

        void OnEnable() => bell.Rang += Show;

        void OnDisable() => bell.Rang -= Show;

        void Show(int count)
        {
            heard++;
            last = count;
        }
    }
}
