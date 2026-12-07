namespace FyuuStudio.Project;

/// @brief Tracks the open native World destination and editable environment, without a second serialization format.
internal sealed class WorldDocument
{
    internal const string Extension = ".fyworld";
    internal string FilePath { get; }
    internal WorldEnvironment Environment { get; private set; }

    internal WorldDocument(string filePath, WorldEnvironment environment)
    {
        environment.Validate();
        FilePath = Path.GetFullPath(filePath);
        Environment = environment;
    }

    /// @brief Records environment changes after Runtime accepts them.
    internal void SetEnvironment(WorldEnvironment environment)
    {
        environment.Validate(); Environment = environment;
    }

}
