using System.Text;

namespace ApolloIdentityd;

/// <summary>
/// Minimal thread-safe file logger for the sidecar.
/// </summary>
internal static class Log
{
    private static readonly object Gate = new();
    private static readonly string FilePath = ResolvePath();

    public static void Write(string message)
    {
        var line = $"{DateTime.Now:yyyy-MM-dd HH:mm:ss.fff} {message}";
        lock (Gate)
        {
            try
            {
                var info = new FileInfo(FilePath);
                if (info.Exists && info.Length > 4 * 1024 * 1024)
                {
                    var backup = FilePath + ".1";
                    File.Delete(backup);
                    File.Move(FilePath, backup);
                }
                File.AppendAllText(FilePath, line + Environment.NewLine, Encoding.UTF8);
            }
            catch
            {
                // Logging must never take the sidecar down.
            }
        }
    }

    private static string ResolvePath()
    {
        try
        {
            var root = Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData);
            if (string.IsNullOrWhiteSpace(root))
            {
                root = Path.GetTempPath();
            }
            var dir = Path.Combine(root, "Apollo");
            Directory.CreateDirectory(dir);
            return Path.Combine(dir, "identityd.log");
        }
        catch
        {
            return Path.Combine(Path.GetTempPath(), "apollo-identityd.log");
        }
    }
}
