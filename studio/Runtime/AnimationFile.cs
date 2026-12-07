using System.Numerics;
using System.Text.Json;

namespace FyuuStudio.Runtime;

/// @brief Dispatches external codecs; the editor and sampler only consume AnimationDocument.
internal static class AnimationFile
{
    internal const string Extension = ".animation.json";
    internal sealed record KeyData(string Bone, uint Frame, float[] Translation, float[] Rotation, float[] Scale, AnimationCurves Curves);
    internal sealed record DocumentData(string Kind, int Version, string Name, double FramesPerSecond, KeyData[] Keys, AnimationWeightKey[] Weights,AnimationIKKey[] IK,AnimationVisibilityKey[] Visibility,Dictionary<string, string>? Metadata);
    private static readonly JsonSerializerOptions Options = new() { WriteIndented = true };
    internal static AnimationDocument Read(string path)
    {
        if (Path.GetExtension(path).Equals(".vmd", StringComparison.OrdinalIgnoreCase)) return MmdMotion.ReadDocument(path);
        if (!path.EndsWith(Extension, StringComparison.OrdinalIgnoreCase)) throw new NotSupportedException("Unsupported animation format. Use .animation.json or the optional .vmd adapter.");
        return Decode(JsonSerializer.Deserialize<DocumentData>(File.ReadAllText(path)) ?? throw new InvalidDataException("Invalid animation file."));
    }
    /// @brief Validates the same editable action schema for standalone export and embedded World source.
    internal static AnimationDocument Decode(DocumentData file) {
        if (file.Kind != "FyuuStudioAnimation" || file.Version != 2 || file.Keys is null || file.Weights is null||file.IK is null||file.Visibility is null||file.Keys.Length > 1_000_000) throw new InvalidDataException("Unsupported animation document.");
        var keys = file.Keys.Select(Key =>
        {
            if (Key.Translation is not { Length: 3 } || Key.Rotation is not { Length: 4 } || Key.Scale is not { Length: 3 } || Key.Curves is null) throw new InvalidDataException("Invalid animation key.");
            return new AnimationKey(Key.Bone, Key.Frame, new(Key.Translation[0], Key.Translation[1], Key.Translation[2]),
                new(Key.Rotation[0], Key.Rotation[1], Key.Rotation[2], Key.Rotation[3]), new(Key.Scale[0], Key.Scale[1], Key.Scale[2]), Key.Curves);
        });
        return new(file.Name, keys, file.Metadata, file.FramesPerSecond,file.Weights,file.IK,file.Visibility);
    }
    internal static void Write(AnimationDocument document, string path)
    {
        if (Path.GetExtension(path).Equals(".vmd", StringComparison.OrdinalIgnoreCase)) { MmdMotion.WriteDocument(document, path); return; }
        if (!path.EndsWith(Extension, StringComparison.OrdinalIgnoreCase)) throw new NotSupportedException("Choose .animation.json, or explicitly export to .vmd.");
        var temporary = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try { File.WriteAllText(temporary, JsonSerializer.Serialize(Encode(document), Options)); File.Move(temporary, path, true); }
        finally { if (File.Exists(temporary)) File.Delete(temporary); }
    }
    /// @brief Encodes source keys and mappings without writing a second action file during World saves.
    internal static DocumentData Encode(AnimationDocument document) {
        var keys=document.Keys.Select(Key=>new KeyData(Key.Bone,Key.Number,[Key.Translation.X,Key.Translation.Y,Key.Translation.Z],
            [Key.Rotation.X,Key.Rotation.Y,Key.Rotation.Z,Key.Rotation.W],[Key.Scale.X,Key.Scale.Y,Key.Scale.Z],Key.Curves)).ToArray();
        return new("FyuuStudioAnimation",2,document.Name,document.FrameRate,keys,document.WeightKeys.ToArray(),document.IKKeys.ToArray(),document.VisibilityKeys.ToArray(),new(document.Metadata));
    }
}
