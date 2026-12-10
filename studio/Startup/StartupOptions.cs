#nullable enable

using System.Globalization;
using FyuuStudio.Interop;

namespace FyuuStudio.Startup;

/// @brief Typed launch arguments for the graphics backend and physical device selection.
internal readonly record struct StartupOptions(Fyuu_RenderBackend Backend, Fyuu_DeviceSelection DeviceSelection)
{
    private static readonly Dictionary<string, Fyuu_RenderBackend> Backends = new(StringComparer.OrdinalIgnoreCase)
    {
        ["auto"] = Fyuu_RenderBackend.FYUU_RENDER_BACKEND_DEFAULT,
        ["d3d12"] = Fyuu_RenderBackend.FYUU_RENDER_BACKEND_D3D12,
        ["vulkan"] = Fyuu_RenderBackend.FYUU_RENDER_BACKEND_VULKAN,
        ["opengl"] = Fyuu_RenderBackend.FYUU_RENDER_BACKEND_OPENGL,
        ["webgpu"] = Fyuu_RenderBackend.FYUU_RENDER_BACKEND_WEBGPU,
        ["metal"] = Fyuu_RenderBackend.FYUU_RENDER_BACKEND_METAL
    };

    private static readonly Dictionary<string, Fyuu_DeviceSelectionPolicy> DevicePolicies = new(StringComparer.OrdinalIgnoreCase)
    {
        ["prefer-performance"] = Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_PREFER_PERFORMANCE,
        ["prefer-integrated"] = Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_PREFER_INTEGRATED,
        ["most-dedicated-memory"] = Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_MOST_DEDICATED_MEMORY,
        ["most-features"] = Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_MOST_FEATURES,
        ["prefer-vendor"] = Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_PREFER_VENDOR,
        ["require-capabilities"] = Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES
    };

    internal static IReadOnlyDictionary<string, Fyuu_RenderBackend> BackendChoices => Backends;
    internal static IEnumerable<string> DevicePolicyNames => DevicePolicies.Keys;

    internal static string HelpText => $"""
        Usage: FyuuStudio [options]

          --backend <name>                 {string.Join(", ", Backends.Keys)}
          --device-selection <policy>      {string.Join(", ", DevicePolicies.Keys)}
          --vendor-id <id>                 Decimal or 0x-prefixed hexadecimal PCI vendor ID for prefer-vendor.
          --required-capabilities <names>  Comma-separated names for require-capabilities.
                                           {CapabilityNames}
          -h, --help                       Show this help.

        Omitted options use saved Graphics preferences. The initial choices are auto and prefer-performance.
        """;

    private const string CapabilityNames = "mesh-shader, task-shader, ray-tracing-pipeline, acceleration-structure";

    /// @brief Validates command-line values and fills the union member selected by the device policy.
    /// @throws ArgumentException An option is invalid, repeated, or missing a required value.
    internal static StartupOptions Parse(string[] args, StartupOptions saved = default)
    {
        var options = ReadOptions(args);
        var backend = options.TryGetValue("--backend", out var backendName) ? ParseBackend(backendName) : saved.Backend;
        var vendor = options.GetValueOrDefault("--vendor-id");
        var capabilities = options.GetValueOrDefault("--required-capabilities");
        if (options.TryGetValue("--device-selection", out var policyName))
        {
            return new StartupOptions(backend, ParseDeviceSelection(policyName, vendor, capabilities));
        }
        if (vendor is not null)
        {
            throw new ArgumentException("--vendor-id requires --device-selection prefer-vendor.");
        }
        if (capabilities is not null)
        {
            throw new ArgumentException("--required-capabilities requires --device-selection require-capabilities.");
        }
        return new StartupOptions(backend, saved.DeviceSelection);
    }

    /// @brief Applies the same value checks to graphics settings entered through the UI or loaded from disk.
    internal static StartupOptions FromPreferences(GraphicsPreferences values) => new(
        ParseBackend(values.Backend), ParseDeviceSelection(values.DeviceSelection, values.VendorId, values.RequiredCapabilities));

    /// @brief Produces the canonical names and the additional fields for the selected policy.
    internal GraphicsPreferences ToPreferences()
    {
        var backend = Backend;
        var selection = DeviceSelection;
        var policy = DevicePolicies.Single(entry => entry.Value == selection.policy).Key;
        return new GraphicsPreferences(Backends.Single(entry => entry.Value == backend).Key, policy,
            policy == "prefer-vendor" ? $"0x{selection.vendor_id:X}" : null,
            policy == "require-capabilities" ? FormatCapabilities(selection.required) : null);
    }

    private static Fyuu_RenderBackend ParseBackend(string? name)
    {
        if (name is not null && Backends.TryGetValue(name, out var backend))
        {
            return backend;
        }
        throw new ArgumentException($"Invalid --backend value '{name}'. Choose {string.Join(", ", Backends.Keys)}.");
    }

    private static Fyuu_DeviceSelection ParseDeviceSelection(string? name, string? vendor, string? capabilities)
    {
        if (name is null || !DevicePolicies.TryGetValue(name, out var policy))
        {
            throw new ArgumentException($"Invalid --device-selection value '{name}'. Choose {string.Join(", ", DevicePolicies.Keys)}.");
        }
        var selection = new Fyuu_DeviceSelection { policy = policy };
        if (policy == Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_PREFER_VENDOR)
        {
            selection.vendor_id = ParseVendorId(vendor ?? throw new ArgumentException("prefer-vendor requires --vendor-id."));
        }
        else if (vendor is not null)
        {
            throw new ArgumentException("--vendor-id requires --device-selection prefer-vendor.");
        }

        if (policy == Fyuu_DeviceSelectionPolicy.FYUU_DEVICE_SELECTION_REQUIRE_CAPABILITIES)
        {
            selection.required = ParseCapabilities(capabilities ?? throw new ArgumentException("require-capabilities requires --required-capabilities."));
        }
        else if (capabilities is not null)
        {
            throw new ArgumentException("--required-capabilities requires --device-selection require-capabilities.");
        }

        return selection;
    }

    private static Dictionary<string, string> ReadOptions(string[] args)
    {
        var options = new Dictionary<string, string>(StringComparer.Ordinal);
        for (var index = 0; index < args.Length; index++)
        {
            var argument = args[index];
            var separator = argument.IndexOf('=');
            var name = separator < 0 ? argument : argument[..separator];
            if (name is not ("--backend" or "--device-selection" or "--vendor-id" or "--required-capabilities"))
            {
                throw new ArgumentException($"Unknown argument '{name}'.");
            }

            if (separator < 0 && (index + 1 == args.Length || args[index + 1].StartsWith("--", StringComparison.Ordinal)))
            {
                throw new ArgumentException($"{name} requires a value.");
            }

            var value = separator < 0 ? args[++index] : argument[(separator + 1)..];
            if (string.IsNullOrWhiteSpace(value))
            {
                throw new ArgumentException($"{name} requires a value.");
            }
            if (!options.TryAdd(name, value))
            {
                throw new ArgumentException($"{name} was specified more than once.");
            }
        }
        return options;
    }

    private static uint ParseVendorId(string value)
    {
        var hexadecimal = value.StartsWith("0x", StringComparison.OrdinalIgnoreCase);
        var digits = hexadecimal ? value.AsSpan(2) : value.AsSpan();
        var style = hexadecimal ? NumberStyles.AllowHexSpecifier : NumberStyles.None;
        if (!uint.TryParse(digits, style, CultureInfo.InvariantCulture, out var vendorId))
        {
            throw new ArgumentException($"Invalid --vendor-id value '{value}'. Use a decimal or hexadecimal uint32.");
        }
        return vendorId;
    }

    private static Fyuu_DeviceCapabilities ParseCapabilities(string value)
    {
        var required = new Fyuu_DeviceCapabilities();
        foreach (var capability in value.Split(',', StringSplitOptions.TrimEntries))
        {
            switch (capability.ToLowerInvariant())
            {
                case "mesh-shader":
                    required.mesh_shader = 1;
                    break;
                case "task-shader":
                    required.task_shader = 1;
                    break;
                case "ray-tracing-pipeline":
                    required.ray_tracing_pipeline = 1;
                    break;
                case "acceleration-structure":
                    required.acceleration_structure = 1;
                    break;
                default:
                    throw new ArgumentException($"Invalid required capability '{capability}'. Choose {CapabilityNames}.");
            }
        }
        return required;
    }

    private static string FormatCapabilities(Fyuu_DeviceCapabilities capabilities)
    {
        (byte Enabled, string Name)[] values =
        [
            (capabilities.mesh_shader, "mesh-shader"),
            (capabilities.task_shader, "task-shader"),
            (capabilities.ray_tracing_pipeline, "ray-tracing-pipeline"),
            (capabilities.acceleration_structure, "acceleration-structure")
        ];
        return string.Join(',', values.Where(value => value.Enabled != 0).Select(value => value.Name));
    }
}
