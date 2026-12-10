using System.Collections.ObjectModel;
using System.Windows.Input;

namespace FyuuStudio.ViewModels;

/// @brief A File menu label and its window command, bound by MainWindow.axaml.
internal sealed record MenuEntry(string Header, ICommand Command);

/// @brief Binds a recent world file to the shared open command on the start page.
internal sealed record RecentWorldEntry(string Path, ICommand OpenCommand)
{
    public string Name => System.IO.Path.GetFileNameWithoutExtension(Path);
    public string Folder => System.IO.Path.GetDirectoryName(Path) ?? "";
}

/// @brief Supplies the File menu and recent world list for the start page.
internal sealed class StartPageViewModel(ICommand newWorld, ICommand openWorld, ICommand openRecentWorld)
{
    public IReadOnlyList<MenuEntry> FileMenuItems { get; } =
    [
        new("_New World", newWorld),
        new("_Open World…", openWorld)
    ];

    public ObservableCollection<RecentWorldEntry> RecentWorlds { get; } = [];

    /// @brief Refreshes the start page after loading or updating the recent file history.
    internal void SetRecentWorlds(IEnumerable<string> paths)
    {
        RecentWorlds.Clear();
        foreach (var path in paths)
        {
            RecentWorlds.Add(new RecentWorldEntry(path, openRecentWorld));
        }
    }
}

/// @brief Supplies File actions while a world document is open.
internal sealed class EditorPageViewModel(ICommand saveWorld, ICommand closeWorld)
{
    public IReadOnlyList<MenuEntry> FileMenuItems { get; } =
    [
        new("_Save World", saveWorld),
        new("_Close World", closeWorld)
    ];
}
