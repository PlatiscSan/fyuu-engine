namespace FyuuStudio.Project;

/// @brief World creation parameters; gravity is world-space m/s² and hemisphere radiance is linear RGB.
internal sealed record WorldEnvironment(float GravityX = 0, float GravityY = 0, float GravityZ = -9.81f,
    float Red = .35f, float Green = .45f, float Blue = .65f, float ChunkSize = 32f,
    float GroundRed = .08f, float GroundGreen = .07f, float GroundBlue = .05f, WorldEnvironmentImage? Image = null)
{
    /// @brief Validates the Runtime contract before creating or restoring a world.
    internal void Validate()
    {
        if(!float.IsFinite(ChunkSize)||ChunkSize<=0){throw new ArgumentException("World chunk size must be finite and positive.");}
        if (!float.IsFinite(GravityX) || !float.IsFinite(GravityY) || !float.IsFinite(GravityZ))
            throw new ArgumentException("Gravity components must be finite.");
        if (!float.IsFinite(Red) || !float.IsFinite(Green) || !float.IsFinite(Blue) || Red < 0 || Green < 0 || Blue < 0)
            throw new ArgumentException("Sky radiance must be finite, nonnegative linear RGB.");
        if (!float.IsFinite(GroundRed) || !float.IsFinite(GroundGreen) || !float.IsFinite(GroundBlue) || GroundRed < 0 || GroundGreen < 0 || GroundBlue < 0)
        { throw new ArgumentException("Ground radiance must be finite, nonnegative linear RGB."); }
        if (Image is { } image)
        {
            ulong texelSize=image.Format switch {0 or 1=>4,3=>8,9=>16,_=>throw new ArgumentException("Unsupported environment image format.")};
            if(image.Width==0 || image.Height==0 || image.Width!=2UL*image.Height || image.MipLevels==0 ||
                !float.IsFinite(image.Intensity) || image.Intensity<0 || !float.IsFinite(image.Rotation)) { throw new ArgumentException("Invalid environment image."); }
            ulong size=0; uint width=image.Width,height=image.Height;
            for(uint level=0;level<image.MipLevels;++level) {
                size=checked(size+checked((ulong)width*height*texelSize));
                if(level+1<image.MipLevels && width==1 && height==1) { throw new ArgumentException("Environment mip count exceeds its dimensions."); }
                width=Math.Max(1u,width/2);height=Math.Max(1u,height/2);
            }
            if(size!=(ulong)image.Pixels.LongLength) { throw new ArgumentException("Environment payload does not match its format and mips."); }
        }
    }
}

/// @brief Owns a 2:1 equirectangular environment source independently of native borrowed pointers.
internal sealed record WorldEnvironmentImage(uint Width, uint Height, uint Format, byte[] Pixels, uint MipLevels, float Intensity, float Rotation);
