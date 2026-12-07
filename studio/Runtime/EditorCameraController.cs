using System.Numerics;
using Avalonia.Input;

namespace FyuuStudio.Runtime;

/// @brief Navigation in a Z-up world; camera +Z is forward and +Y is down.
internal sealed class EditorCameraController
{
	public object SyncRoot { get; } = new();
	private FyuuCamera _camera;
	private readonly HashSet<Key> _keys = [];
	private float _yaw;
	private float _pitch;
	public bool Initialized { get; private set; }
	public bool Dirty { get; private set; }
	public float MovementSpeed { get; set; } = 5f;
	public FyuuCamera Camera => _camera;

	public unsafe void Synchronize(FyuuCamera camera)
	{
		_camera = camera;
		var forward = Vector3.Transform(Vector3.UnitZ, Rotation());
		_pitch = MathF.Asin(Math.Clamp(forward.Z, -1f, 1f));
		var right = Vector3.Transform(Vector3.UnitX, Rotation());
		_yaw = forward.X * forward.X + forward.Y * forward.Y > 1e-8f
			? MathF.Atan2(forward.Y, forward.X) : MathF.Atan2(right.X, -right.Y);
		Initialized = true;
		Dirty = false;
	}

	private unsafe Quaternion Rotation() => new(
		_camera.Rotation[0], _camera.Rotation[1], _camera.Rotation[2], _camera.Rotation[3]);

	public void SetKey(Key key, bool pressed)
	{
		if (pressed) _keys.Add(key); else _keys.Remove(key);
	}
	public void ResetInput() => _keys.Clear();
	public void Clear() { ResetInput(); Initialized = false; Dirty = false; }
	public void Submitted() => Dirty = false;

	public unsafe void Look(float dx, float dy)
	{
		if (!Initialized || (dx == 0 && dy == 0)) return;
		_yaw = MathF.IEEERemainder(_yaw - dx * .004f, MathF.Tau);
		_pitch = Math.Clamp(_pitch - dy * 0.004f, -1.55f, 1.55f);
		var forward = new Vector3(MathF.Cos(_yaw) * MathF.Cos(_pitch), MathF.Sin(_yaw) * MathF.Cos(_pitch), MathF.Sin(_pitch));
		var right = Vector3.Normalize(Vector3.Cross(forward, Vector3.UnitZ));
		var down = Vector3.Cross(forward, right);
		var rotation = Quaternion.Normalize(Quaternion.CreateFromRotationMatrix(new Matrix4x4(
			right.X, right.Y, right.Z, 0, down.X, down.Y, down.Z, 0,
			forward.X, forward.Y, forward.Z, 0, 0, 0, 0, 1)));
		_camera.Rotation[0] = rotation.X;
		_camera.Rotation[1] = rotation.Y;
		_camera.Rotation[2] = rotation.Z;
		_camera.Rotation[3] = rotation.W;
		Dirty = true;
	}

	public void Update(float seconds)
	{
		if (!Initialized || seconds <= 0 || !float.IsFinite(seconds)) return;
		var direction = Vector3.Transform(new Vector3(
			(_keys.Contains(Key.D) ? 1 : 0) - (_keys.Contains(Key.A) ? 1 : 0),
			0,
			(_keys.Contains(Key.W) ? 1 : 0) - (_keys.Contains(Key.S) ? 1 : 0)), Rotation());
		direction.Z += (_keys.Contains(Key.E) ? 1 : 0) - (_keys.Contains(Key.Q) ? 1 : 0);
		if (direction.LengthSquared() <= 1e-8f) return;
		var boost = _keys.Contains(Key.LeftShift) || _keys.Contains(Key.RightShift) ? 4f : 1f;
		MoveWorld(Vector3.Normalize(direction) * MovementSpeed * boost * Math.Clamp(seconds, 0, .05f));
	}

	/// @brief Perspective dolly or orthographic zoom; no hidden editor camera is created.
	public void Dolly(float steps)
	{
		if (!Initialized || steps == 0) return;
		if (_camera.Projection == 1)
		{
			_camera.OrthographicVerticalSize = Math.Clamp(_camera.OrthographicVerticalSize * MathF.Exp(-Math.Clamp(steps, -50, 50) * .15f), .001f, 1e6f);
			Dirty = true;
		}
		else MoveWorld(Vector3.Transform(new Vector3(0, 0, steps * MovementSpeed * .2f), Rotation()));
	}
	/// @brief Drag pans in camera right/down axes, scaled to viewport height.
	public void Pan(float dx, float dy, float height)
	{
		if (!Initialized || height <= 0) return;
		var extent = _camera.Projection == 1 ? _camera.OrthographicVerticalSize : MovementSpeed;
		MoveWorld(Vector3.Transform(new Vector3(-dx, -dy, 0) * (extent / height), Rotation()));
	}
	private unsafe void MoveWorld(Vector3 movement)
	{
		if (!Initialized) return;
		_camera.Position[0] += movement.X;
		_camera.Position[1] += movement.Y;
		_camera.Position[2] += movement.Z;
		Dirty = true;
	}
}
