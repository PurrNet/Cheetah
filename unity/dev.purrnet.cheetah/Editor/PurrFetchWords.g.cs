// Written by tools/fetch_words.mjs from frontends/purr-fetch.json: change the table, and run it.
namespace PurrNet.Cheetah.Editor
{
    // What the fetch of the package's own purr counts by, and what it says: the one table every engine's has
    static class PurrFetchWords
    {
        internal const int Attempts = 6;
        internal const int SilenceMs = 30000;
        internal const int Redirects = 8;
        internal const int Renames = 41;
        internal const int RenameWaitMs = 250;
        internal const int LockWaitMs = 200;
        internal const int LockTries = 5;
        internal static readonly int[] WaitsMs = { 2000, 4000, 8000 };

        internal static string Unread() =>
            $"The package's Release~/purr.json can't be read. Install the package again, or set another purr in Project Settings > PurrNet Cheetah or the environment variable PURR_COMMAND.";

        internal static string Invalid(string host) =>
            $"The package's Release~/purr.json has an invalid archive for {host}. Install the package again, or set another purr in Project Settings > PurrNet Cheetah or the environment variable PURR_COMMAND.";

        internal static string Missing(string version, string host) =>
            $"purr {version} has no release for this system ({host}). Build purr from source and set its path in Project Settings > PurrNet Cheetah or the environment variable PURR_COMMAND.";

        internal static string Failed(string version, string why, string url, string folder) =>
            $"purr {version}, which builds the game, couldn't be downloaded: {why}. Press Play or Build now to try again. Or download {url}, unpack it as the folder {folder}, or set another purr in Project Settings > PurrNet Cheetah or the environment variable PURR_COMMAND.";

        internal static string Other(string named, string purr, string has, string version) =>
            $"{named} names {purr}{has}, but the package needs purr {version}. Set a purr {version} there, or clear it to use the package's own.";

        internal static string Absent(string named, string purr) =>
            $"{named} names {purr}, which isn't there. Set the path of a purr's bin/purr there, or clear it to use the package's own.";

        internal static string NoFolder(string path) =>
            $"can't create {path}. Check that the disk has room and that you may write there";

        internal static string NoWrite(string path) =>
            $"can't write {path}. Check that the disk has room and that you may write there";

        internal static string NoRead(string path) =>
            $"can't read {path}";

        internal static string NoRename(string from, string to) =>
            $"can't rename {from} to {to}";

        internal static string Address(string url) =>
            $"{url} isn't an http or https address";

        internal static string Unreachable(string url, string why) =>
            $"can't reach {url} ({why})";

        internal static string NoTls(string url) =>
            $"{url} has no secure connection this system trusts. Check this machine's date and certificates";

        internal static string NoOpenssl(string url) =>
            $"{url} needs OpenSSL for its secure connection, and this system has none that loads (libssl.so.4, libssl.so.3 or libssl.so.1.1). Install the system's openssl package";

        internal static string Insecure(string url, string to) =>
            $"{url} redirects to {to}, which isn't https";

        internal static string Nowhere(string url, long status) =>
            $"{url} redirects ({status}) without an address";

        internal static string Round(string url) =>
            $"{url} redirects too many times";

        internal static string Gone(string url) =>
            $"{url} isn't there (404), so that release may have been removed";

        internal static string Status(string url, long status) =>
            $"{url} answered with HTTP {status}";

        internal static string NoResume(string url, long start) =>
            $"{url} can't be resumed from byte {start}";

        internal static string WrongPart(string url) =>
            $"{url} sent the wrong part of the file";

        internal static string Longer(string url, long bytes) =>
            $"{url} is longer than the expected {bytes} bytes";

        internal static string Cut(string url, long got, long bytes) =>
            $"{url} ended after {got} of {bytes} bytes";

        internal static string Silent(string url, long seconds) =>
            $"{url} didn't answer for {seconds} seconds";

        internal static string Tried(string why, long times) =>
            $"{why} (asked {times} times)";

        internal static string WrongHash(string url, string hash, string expected) =>
            $"{url} has the wrong SHA-256, {hash} instead of {expected}";

        internal static string Damaged(string url, string why) =>
            $"{url} is damaged ({why})";

        internal static string Outside(string url, string name) =>
            $"{url} has a file that would land outside its folder ({name})";

        internal static string NotPurr(string url, string program) =>
            $"{url} has no bin/{program}, so it isn't purr for this system";
    }
}
