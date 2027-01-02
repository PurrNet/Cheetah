using System;
using System.Text;

namespace PurrNet.Cheetah.Unity
{
    // Packets between players' machines (purr_embed_send_packet), for the C# side's Session.SendPacket and Subscribe
    // (Runtime/CSharp/PurrPackets.cs): the running game's half of them.
    public sealed unsafe partial class PurrRunner
    {
        internal static Action PacketsFrame; // Hands on what came: the C# side sets it

        internal const int PacketBytes = (int)PurrPacketNumbers.Bytes;

        static int gamesMade;
        int gameMade;

        // Another number for each game this program has run, 0 while none runs (a page's hasn't loaded yet)
        internal int PacketsRun => embed != IntPtr.Zero && schema != null ? gameMade : 0;

        internal uint PacketType(string name, string shape)
        {
            fixed (byte* named = Encoding.UTF8.GetBytes(name + "\0"), shaped = Encoding.UTF8.GetBytes(shape + "\0")) return library.PacketType(embed, named, shaped);
        }

        internal bool HearPackets(uint[] types, int count)
        {
            fixed (uint* at = types) return library.HearPackets(embed, at, (uint)count) != 0;
        }

        // `players` null: everyone else
        internal bool SendPacket(uint type, uint[] players, int count, byte[] bytes, int size)
        {
            packetsWritten = true;
            fixed (uint* to = players)
            fixed (byte* data = bytes) return library.SendPacket(embed, type, to, (uint)count, data, (uint)size) != 0;
        }

        bool packetsWritten; // Since the match's frame, whose datagrams went before the game's scripts ran

        void LateUpdate()
        {
            if (!packetsWritten) return;
            packetsWritten = false;
            if (stepping || embed == IntPtr.Zero) return; // (A step on its way has them until it ends)
            FlushNetwork();
        }

        void FlushNetwork()
        {
            if (networkNow is IPurrNetworkFlushes flushes && !(networkNow is UnityEngine.Object gone && gone == null)) flushes.Flush(this);
        }

        // The next that came into `bytes`, and how many it is: -1 for none
        internal int PacketNext(byte[] bytes, out uint sender, out uint type)
        {
            var next = stackalloc byte[8 + PacketBytes]; // Its sender, its type, its bytes
            var size = library.PacketNext(embed, next) - 8;
            sender = type = 0;
            if (size < 0) return -1;
            sender = ((uint*)next)[0];
            type = ((uint*)next)[1];
            new ReadOnlySpan<byte>(next + 8, size).CopyTo(bytes);
            return size;
        }
    }
}
