namespace FyuuStudio.Project;

/// @brief Editor-owned playback settings; Runtime remains responsible for advancing playback time.
internal sealed record AnimationPlayback(int Clip, double Time = 0, bool Looping = true, float Speed = 1, bool Playing = false,
    string? MotionPath = null)
{
    internal void Validate()
    {
        if (Clip < 0 || !double.IsFinite(Time) || Time < 0 || !float.IsFinite(Speed) || Speed < 0)
            throw new ArgumentException("Invalid animation clip, time or speed.");
    }
}
