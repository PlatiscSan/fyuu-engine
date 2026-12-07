using System.Numerics;
using System.Text.Json;

namespace FyuuStudio.Runtime;

/// @brief User-authored local rotation constraint; no bone names or anatomical axes are inferred.
internal sealed record JointConstraint(int Mode, Vector3 Axis, float Minimum, float Maximum, Quaternion Reference)
{
	internal void Validate()
	{
		if (Mode is < 0 or > 2) throw new InvalidDataException("Unknown joint constraint mode.");
		if (Mode == 0) return;
		RotationInput.Normalize(Reference.X, Reference.Y, Reference.Z, Reference.W);
		if (Mode == 2) return;
		if (!float.IsFinite(Minimum) || !float.IsFinite(Maximum) ||
			Minimum < -179.9f || Maximum > 179.9f || Minimum > Maximum || Maximum - Minimum > 179.9f ||
			!float.IsFinite(Axis.X) || !float.IsFinite(Axis.Y) || !float.IsFinite(Axis.Z) ||
			(!float.IsFinite(Axis.LengthSquared()) || Axis.LengthSquared() < 1e-8f))
			throw new InvalidDataException("A hinge needs a nonzero local axis and an ordered interval narrower than 180 degrees.");
	}
	/// @brief Projects an animation-offset quaternion onto the configured reference-relative hinge or lock.
	internal Quaternion Clamp(Quaternion rotation)
	{
		if (Mode == 0) return rotation;
		var reference = Quaternion.Normalize(Reference);
		if (Mode == 2) return reference;
		var axis = Vector3.Normalize(Axis); var relative = Quaternion.Normalize(Quaternion.Conjugate(reference) * rotation);
		if (relative.W < 0) relative = new(-relative.X, -relative.Y, -relative.Z, -relative.W);
		var projection = Vector3.Dot(new(relative.X, relative.Y, relative.Z), axis);
		var angle = 2 * MathF.Atan2(projection, relative.W) * 180 / MathF.PI;
		return Quaternion.Normalize(reference * Quaternion.CreateFromAxisAngle(axis, Math.Clamp(angle, Minimum, Maximum) * MathF.PI / 180));
	}
	internal bool Contains(Quaternion rotation) => MathF.Abs(Quaternion.Dot(Quaternion.Normalize(rotation), Clamp(rotation))) >= 1 - 1e-6f;
}

/// @brief Immutable workspace rig profile shared by animations of one asset; no imported asset data is rewritten.
internal sealed class JointConstraintProfile
{
	private sealed record FileData(int Version, Dictionary<string, JointConstraint> Joints);
	private static readonly JsonSerializerOptions Options = new() { IncludeFields = true };
	private readonly Dictionary<string, JointConstraint> _joints;
	internal static JointConstraintProfile Empty { get; } = new(new(StringComparer.Ordinal));
	private JointConstraintProfile(Dictionary<string, JointConstraint> joints) { _joints = joints; }
	internal bool TryGetValue(string bone, out JointConstraint constraint) => _joints.TryGetValue(bone, out constraint!);
	internal static JointConstraintProfile Load(string path)
	{
		if (!File.Exists(path)) return Empty;
		var file = JsonSerializer.Deserialize<FileData>(File.ReadAllText(path), Options)
			?? throw new InvalidDataException("Invalid joint constraint profile.");
		if (file.Version != 1 || file.Joints is null) throw new InvalidDataException("Unsupported joint constraint profile.");
		foreach (var pair in file.Joints)
		{
			if (string.IsNullOrWhiteSpace(pair.Key) || pair.Value is null) throw new InvalidDataException("Invalid constrained bone.");
			pair.Value.Validate();
		}
		return new(file.Joints);
	}
	internal JointConstraintProfile With(string bone, JointConstraint constraint)
	{
		if (string.IsNullOrWhiteSpace(bone)) throw new ArgumentException("A constrained joint requires a name.");
		constraint.Validate(); var constraints = new Dictionary<string, JointConstraint>(_joints, StringComparer.Ordinal);
		if (constraint.Mode == 0) constraints.Remove(bone); else constraints[bone] = constraint;
		return new(constraints);
	}
	internal void Save(string path)
	{
		Directory.CreateDirectory(Path.GetDirectoryName(path)!);
		var temporary = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
		try { File.WriteAllText(temporary, JsonSerializer.Serialize(new FileData(1, _joints), Options)); File.Move(temporary, path, true); }
		finally { if (File.Exists(temporary)) File.Delete(temporary); }
	}
}
