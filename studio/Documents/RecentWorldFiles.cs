#nullable enable

using System.Text.Json;

namespace FyuuStudio.Documents;

/// @brief Reads and writes the per-user list of recently opened world files.
internal sealed class RecentWorldFiles(string historyPath)
{
    internal const int MaxEntries = 8;

    internal static StringComparer PathComparer { get; } =
        OperatingSystem.IsWindows() ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal;

    internal static string DefaultPath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData, Environment.SpecialFolderOption.DoNotVerify),
        "FyuuStudio", "recent-worlds.json");

    /// @brief Loads paths in most-recent-first order without accessing the world files themselves.
    internal async Task<string[]> ReadAsync()
    {
        try
        {
            await using var input = new FileStream(historyPath, FileMode.Open, FileAccess.Read,
                FileShare.Read | FileShare.Delete, bufferSize: 4096, useAsync: true);
            var paths = await JsonSerializer.DeserializeAsync<string[]>(input);
            if (paths is null || paths.Any(path => string.IsNullOrWhiteSpace(path) || !Path.IsPathFullyQualified(path)))
            {
                throw new InvalidDataException($"Expected a list of absolute world file paths in {historyPath}.");
            }

            return paths.Distinct(PathComparer).Take(MaxEntries).ToArray();
        }
        catch (FileNotFoundException)
        {
            return [];
        }
        catch (DirectoryNotFoundException)
        {
            return [];
        }
        catch (JsonException error)
        {
            throw new InvalidDataException($"Could not read the recent worlds list at {historyPath}.", error);
        }
    }

    /// @brief Commits the complete history file once it has been written successfully.
    internal async Task WriteAsync(string[] paths)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(historyPath)!);
        var temporary = historyPath + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            await File.WriteAllBytesAsync(temporary, JsonSerializer.SerializeToUtf8Bytes(paths));
            File.Move(temporary, historyPath, overwrite: true);
        }
        finally
        {
            if (File.Exists(temporary))
            {
                File.Delete(temporary);
            }
        }
    }
}
