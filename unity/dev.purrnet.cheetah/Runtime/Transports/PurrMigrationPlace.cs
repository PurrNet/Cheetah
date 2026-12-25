using System.Globalization;
using System.Net;
using System.Net.Sockets;

namespace PurrNet.Cheetah.Unity
{
    // Encodes and decodes the migration place token (1 to 28 alphanumeric characters, purr/embed.h's
    // purr_embed_network_place) handed to every player of a match with hostMigration = true:
    //   "4" + 4 hex digits of port + 8 hex digits of IPv4 address (13 chars): UDPTransport
    //   "n" + 4 hex digits of port + up to 23 letters/digits: alphanumeric peer IDs (e.g. Steam ID)
    //   "r": PurrTransport, whose relay room is the place by itself
    internal static class PurrMigrationPlace
    {
        internal static string Place(string address, ushort port)
        {
            var hex = port.ToString("x4", CultureInfo.InvariantCulture);
            if (string.IsNullOrEmpty(address)) return null;
            // (Digits alone are an ID, though IPAddress would read a small enough number as an address)
            if ((address.IndexOf('.') >= 0 || address.IndexOf(':') >= 0) && IPAddress.TryParse(address, out var ip))
            {
                if (ip.IsIPv4MappedToIPv6) ip = ip.MapToIPv4();
                if (ip.AddressFamily != AddressFamily.InterNetwork) return null;
                var b = ip.GetAddressBytes();
                return "4" + hex + b[0].ToString("x2", CultureInfo.InvariantCulture) + b[1].ToString("x2", CultureInfo.InvariantCulture)
                           + b[2].ToString("x2", CultureInfo.InvariantCulture) + b[3].ToString("x2", CultureInfo.InvariantCulture);
            }
            if (address.Length > 23) return null;
            for (var i = 0; i < address.Length; i++)
            {
                var c = address[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return null;
            }
            return "n" + hex + address;
        }

        // What Place wrote: false for anything else
        internal static bool Placed(string where, out string address, out ushort port)
        {
            address = null;
            port = 0;
            if (string.IsNullOrEmpty(where)) return false;
            if (where == "r") return true;
            if (where.Length < 6 || !ushort.TryParse(where.Substring(1, 4), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out port)) return false;
            if (where[0] == 'n')
            {
                address = where.Substring(5);
                return true;
            }
            if (where[0] != '4' || where.Length != 13
                || !uint.TryParse(where.Substring(5), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out var ip)) return false;
            address = string.Format(CultureInfo.InvariantCulture, "{0}.{1}.{2}.{3}", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
            return true;
        }
    }
}
