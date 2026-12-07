using System.Globalization;
using Avalonia.Data.Converters;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// <summary>
/// Labels one world item as an object or a camera. The engine description carries only
/// the placement kind, and the editor cannot add display members to it.
/// </summary>
internal sealed class WorldItemKindLabelConverter : IValueConverter
{
	/// <summary>Maps a placement kind to the word the world list shows.</summary>
	/// <param name="value">The <see cref="WorldItemKind"/> of one list entry.</param>
	/// <param name="targetType">Requested target type; the label is always a string.</param>
	/// <param name="parameter">Unused.</param>
	/// <param name="culture">Unused; the label is not localized yet.</param>
	/// <returns>"Camera" for a camera, "Object" for anything else.</returns>
	public object Convert(object? value, Type targetType, object? parameter, CultureInfo culture)
		=> value is WorldItemKind.Light ? "Light" : value is WorldItemKind.Camera ? "Camera" : "Object";

	/// <summary>A label never edits the item it describes.</summary>
	/// <exception cref="NotSupportedException">Always thrown.</exception>
	public object ConvertBack(object? value, Type targetType, object? parameter, CultureInfo culture)
		=> throw new NotSupportedException("A world item kind is not edited through its label.");
}
