#nullable enable

using System.Text.Json;
using System.Text.Json.Serialization;
using FyuuStudio.Runtime;

namespace FyuuStudio.Startup;

/// @brief JSON values and editable form values use the same names as the launch arguments.
internal sealed record GraphicsPreferences(string Backend, string DeviceSelection,
    string? VendorId = null, string? RequiredCapabilities = null);

/// @brief Holds the immutable choices for this launch and the preferences for future launches.
internal sealed class GraphicsSettings
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull,
        WriteIndented = true
    };

    private readonly string _path;

    internal static string DefaultPath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData, Environment.SpecialFolderOption.DoNotVerify),
        "FyuuStudio", "graphics.json");

    internal StartupOptions LaunchOptions { get; }
    internal StartupOptions Preferences { get; private set; }
    internal bool IsCommandLineOverride { get; }

    internal GraphicsSettings(string path, string[] args)
    {
        _path = path;
        Preferences = ReadPreferences(path);
        LaunchOptions = StartupOptions.Parse(args, Preferences);
        IsCommandLineOverride = args.Length != 0;
    }

    /// @brief Saves next-launch preferences for a backend included in the engine build.
    internal bool Save(StartupOptions preferences)
    {
        if (IsCommandLineOverride)
        {
            throw new InvalidOperationException("Graphics settings are locked by the command line for this launch.");
        }
        if (Preferences == preferences)
        {
            return false;
        }

        if (!StudioRuntime.IsBackendBuiltIn(preferences.Backend))
        {
            throw new InvalidOperationException("The selected graphics API is not included in this engine build.");
        }
        Directory.CreateDirectory(Path.GetDirectoryName(_path)!);
        var temporary = _path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(temporary, JsonSerializer.Serialize(preferences.ToPreferences(), JsonOptions));
            File.Move(temporary, _path, overwrite: true);
            Preferences = preferences;
            return true;
        }
        finally
        {
            if (File.Exists(temporary))
            {
                File.Delete(temporary);
            }
        }
    }

    private static StartupOptions ReadPreferences(string path)
    {
        try
        {
            using var input = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            var values = JsonSerializer.Deserialize<GraphicsPreferences>(input, JsonOptions)
                ?? throw new JsonException("Expected a graphics settings object.");
            return StartupOptions.FromPreferences(values);
        }
        catch (FileNotFoundException)
        {
            return default;
        }
        catch (DirectoryNotFoundException)
        {
            return default;
        }
        catch (Exception error) when (error is JsonException or ArgumentException)
        {
            throw new InvalidDataException($"Invalid graphics settings at {path}. {error.Message}", error);
        }
    }
}
