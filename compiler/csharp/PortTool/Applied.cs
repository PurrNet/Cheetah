// What a port showed, written (--apply, and --write): each file only where it is on disk as it was when the port read
// it, by its bytes, so an edit made since (in an IDE, by a pull) is never written over. Nothing here loads Roslyn.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    static class Applied
    {
        public const string ChangedOnDisk = " changed on disk after it was read, so it wasn't written. Port it again.";

        // Writes `after` where the file is `before`; false, writing nothing, where it isn't
        public static bool Write(string path, byte[] before, byte[] after)
        {
            byte[] now;
            try
            {
                now = File.ReadAllBytes(path);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                return false;
            }
            if (!now.AsSpan().SequenceEqual(before))
                return false;
            File.WriteAllBytes(path, after);
            return true;
        }

        static bool WriteShown(string path, string digest, byte[] after)
        {
            byte[] now;
            try
            {
                now = File.ReadAllBytes(path);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                return false;
            }
            if (!string.Equals(Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(now)), digest, StringComparison.OrdinalIgnoreCase))
                return false;
            File.WriteAllBytes(path, after);
            return true;
        }

        // Kept apart from the porter's own, which would load Roslyn
        static string Quote(string text) => JsonSerializer.Serialize(text);

        // `purr port --apply <file>`: the files a --json run showed, each written where it is as that run read it
        public static int Run(string shown, bool json)
        {
            JsonDocument document;
            try
            {
                document = JsonDocument.Parse(File.ReadAllBytes(shown));
            }
            catch (Exception e) when (e is IOException || e is JsonException || e is UnauthorizedAccessException)
            {
                throw new Refused(Program.Failed, $"can't read {shown} as `purr port --json` output: {e.Message}");
            }
            var written = new List<string>();
            var notWritten = new List<string>();
            using (document)
            {
                var root = document.RootElement;
                if (root.ValueKind != JsonValueKind.Object || !root.TryGetProperty("project", out var projectValue) || projectValue.ValueKind != JsonValueKind.String
                    || !root.TryGetProperty("files", out var files) || files.ValueKind != JsonValueKind.Array)
                    throw new Refused(Program.Failed, $"{shown} isn't `purr port --json` output: it has no project and files");
                string project = projectValue.GetString();
                foreach (var file in files.EnumerateArray())
                {
                    if (!file.TryGetProperty("after", out var after) || after.ValueKind != JsonValueKind.String)
                        continue; // Not changed
                    string path = file.GetProperty("path").GetString();
                    string before = file.GetProperty("before").GetString();
                    string full = Path.GetFullPath(Path.IsPathRooted(path) ? path : Path.Combine(project, path));
                    if (WriteShown(full, before, Convert.FromBase64String(after.GetString())))
                        written.Add(path);
                    else
                        notWritten.Add(path);
                }
            }
            int code = notWritten.Count > 0 ? Program.Failed : Program.NothingToDo;
            var text = new StringBuilder();
            if (json)
            {
                text.Append("{\n  \"code\": ").Append(code)
                    .Append(",\n  \"written\": [").Append(string.Join(", ", written.Select(Quote))).Append(']')
                    .Append(",\n  \"notWritten\": [").Append(string.Join(", ", notWritten.Select(Quote))).Append("]\n}\n");
            }
            else
            {
                text.Append(written.Count > 0 ? "Written: " + string.Join(", ", written) + "\n" : notWritten.Count == 0 ? "Nothing to write. The port changed no file.\n" : "");
                foreach (var path in notWritten)
                    text.Append("Not written: ").Append(path).Append(" changed on disk after it was shown, so it wasn't written. Port it again.\n");
            }
            Console.Out.Write(text.ToString());
            return code;
        }
    }
}
