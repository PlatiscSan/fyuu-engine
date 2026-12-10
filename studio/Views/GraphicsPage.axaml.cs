#nullable enable

using Avalonia.Controls;
using Avalonia.Interactivity;
using FyuuStudio.Runtime;
using FyuuStudio.Startup;

namespace FyuuStudio.Views;

public partial class GraphicsPage : ContentPage
{
	/// @brief Displays a readable option while retaining its canonical startup value.
	private sealed record Choice(string Value, string Label)
	{
		public override string ToString() => Label;
	}

	private const string NextLaunchNotice = "Changes take effect the next time FyuuStudio starts.";

	private readonly GraphicsSettings _settings;
	private bool _loading = true;

	internal GraphicsPage(GraphicsSettings settings)
	{
		_settings = settings;
		InitializeComponent();

		var locked = settings.IsCommandLineOverride;
		var values = (locked ? settings.LaunchOptions : settings.Preferences).ToPreferences();
		BackendOption.ItemsSource = StartupOptions.BackendChoices
			.Where(entry => locked ? entry.Key == values.Backend : StudioRuntime.IsBackendBuiltIn(entry.Value))
			.Select(entry => entry.Key)
			.Select(name => new Choice(name, name switch
			{
				"auto" => "Automatic",
				"d3d12" => "Direct3D 12",
				"vulkan" => "Vulkan",
				"opengl" => "OpenGL",
				"webgpu" => "WebGPU",
				"metal" => "Metal",
				_ => name
			})).ToArray();
		DevicePolicyOption.ItemsSource = StartupOptions.DevicePolicyNames.Select(name => new Choice(name, name switch
		{
			"prefer-performance" => "Prefer performance",
			"prefer-integrated" => "Prefer integrated GPU",
			"most-dedicated-memory" => "Most dedicated memory",
			"most-features" => "Most capabilities",
			"prefer-vendor" => "Prefer a vendor",
			"require-capabilities" => "Require capabilities",
			_ => name
		})).ToArray();
		BackendOption.SelectedValue = values.Backend;
		DevicePolicyOption.SelectedValue = values.DeviceSelection;
		VendorIdInput.Text = values.VendorId;
		var selected = values.RequiredCapabilities?.Split(',') ?? [];
		foreach (var option in CapabilityFields.Children.OfType<CheckBox>())
		{
			option.IsChecked = selected.Contains((string)option.Tag!);
		}
		ShowPolicyInputs(values.DeviceSelection);
		GraphicsFields.IsEnabled = !locked;
		StatusText.Text = locked
			? "Graphics settings are locked by the command line for this launch."
			: NextLaunchNotice;
		if (!locked && BackendOption.SelectedItem is null)
		{
			StatusText.Text = $"The saved graphics API '{values.Backend}' is unavailable in this engine build. Choose an available API.";
		}
		_loading = false;
	}

	/// @brief Saves complete selections for the next launch and reports incomplete policy inputs.
	private void OnOptionChanged(object? sender, RoutedEventArgs args)
	{
		if (_loading || _settings.IsCommandLineOverride ||
			BackendOption.SelectedItem is not Choice { Value: var backend } ||
			DevicePolicyOption.SelectedItem is not Choice { Value: var policy })
		{
			return;
		}

		ShowPolicyInputs(policy);
		var vendor = VendorIdInput.IsVisible ? VendorIdInput.Text?.Trim() : null;
		var capabilities = CapabilityFields.IsVisible ? string.Join(',', CapabilityFields.Children.OfType<CheckBox>()
			.Where(option => option.IsChecked == true).Select(option => (string)option.Tag!)) : null;
		if (VendorIdInput.IsVisible && string.IsNullOrWhiteSpace(vendor))
		{
			StatusText.Text = "Enter a PCI vendor ID to save this policy.";
			return;
		}
		if (CapabilityFields.IsVisible && string.IsNullOrEmpty(capabilities))
		{
			StatusText.Text = "Select at least one required capability to save this policy.";
			return;
		}

		try
		{
			var options = StartupOptions.FromPreferences(new GraphicsPreferences(backend, policy, vendor, capabilities));
			StatusText.Text = _settings.Save(options) ? $"Saved. {NextLaunchNotice}" : NextLaunchNotice;
		}
		catch (Exception error) when (error is ArgumentException or InvalidOperationException or IOException or UnauthorizedAccessException)
		{
			StatusText.Text = $"Could not save graphics settings. {error.Message}";
		}
	}

	private void ShowPolicyInputs(string policy)
	{
		VendorIdInput.IsVisible = policy == "prefer-vendor";
		CapabilityFields.IsVisible = policy == "require-capabilities";
	}
}
