using System.Numerics;
using System.Text;

namespace FyuuStudio.Runtime;

/// @brief Optional VMD codec. Its encoding, byte limits and unsupported sections never define the editor's document model.
internal static class MmdMotion
{
    private static Encoding LegacyEncoding() {
        Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);
        return Encoding.GetEncoding(932, EncoderFallback.ExceptionFallback, DecoderFallback.ExceptionFallback);
    }
    private static string Text(BinaryReader reader, int count, Encoding encoding) {
        var bytes = reader.ReadBytes(count);
        if (bytes.Length != count) throw new EndOfStreamException("Truncated VMD string.");
        var end = Array.IndexOf(bytes, (byte)0);
        return encoding.GetString(bytes, 0, end < 0 ? count : end);
    }
    private static float Number(BinaryReader reader) {
        var value = reader.ReadSingle();
        return float.IsFinite(value) ? value : throw new InvalidDataException("Nonfinite VMD value.");
    }

    /// @brief Validates a VMD 0002 stream and binds unambiguous Japanese bone names to submitted node indices.
    /// @note Morph weights, visibility and IK switches become typed channels; camera/light/shadow data remain explicit codec extensions.
    internal static AnimationDocument ReadDocument(string path)
    {
        using var stream = File.OpenRead(path);
        using var reader = new BinaryReader(stream);
        if (Text(reader,30,Encoding.ASCII) != "Vocaloid Motion Data 0002") throw new InvalidDataException("Expected VMD 0002 motion data.");
        var encoding = LegacyEncoding();
        var modelName=Text(reader,20,encoding);
        var count = reader.ReadUInt32();
        if (count > 1_000_000 || (ulong)count * 111 > (ulong)(stream.Length-stream.Position))
            throw new InvalidDataException("Invalid VMD bone-frame count.");
        var keys=new List<AnimationKey>();var unique=new HashSet<(string,uint)>();
        for (var i=0u;i<count;++i) {
            var name=Text(reader,15,encoding); var number=reader.ReadUInt32();
            if (name.Length==0) throw new InvalidDataException("Empty VMD bone name.");
            var position=new Vector3(Number(reader),Number(reader),Number(reader));
            var rotation=RotationInput.Normalize(Number(reader),Number(reader),Number(reader),Number(reader));
            /** @brief Match Assimp's PMX handedness conversion: reflect Z for vectors and X/Y for axial quaternion components. */
            position.Z=-position.Z;rotation=new(-rotation.X,-rotation.Y,rotation.Z,rotation.W);
            var curve=reader.ReadBytes(64);
            if (curve.Length!=64 || curve.Take(16).Any(Value => Value>127)) throw new InvalidDataException("Invalid VMD interpolation curve.");
            if(!unique.Add((name,number)))throw new InvalidDataException($"Duplicate VMD key for '{name}'.");
            keys.Add(new(name,number,position,rotation,Vector3.One,DecodeCurves(curve)));
        }
        var metadata=new Dictionary<string,string>{{"vmd.modelName",modelName}};
        var weights=new List<AnimationWeightKey>();var weightUnique=new HashSet<(string,uint)>();
        if(stream.Position<stream.Length){
            var morphs=reader.ReadUInt32();if(morphs>1_000_000||(ulong)morphs*23>(ulong)(stream.Length-stream.Position)){throw new InvalidDataException("Invalid VMD morph count.");}
            for(var morph=0u;morph<morphs;++morph){
                var name=Text(reader,15,encoding);var frame=reader.ReadUInt32();var weight=Number(reader);
                if(name.Length==0||!weightUnique.Add((name,frame))){throw new InvalidDataException("Empty or duplicate VMD morph key.");}
                weights.Add(new(name,frame,weight));
            }
        }
        /// @brief Preserve only unsupported sections, without retaining a duplicate byte copy of parsed morph or IK channels.
        foreach (var section in new[]{("vmd.camera",61),("vmd.light",28),("vmd.shadow",9)}) {
            if(stream.Position==stream.Length) break;
            var begin=stream.Position;var records=reader.ReadUInt32(); var bytes=(ulong)records*(uint)section.Item2;
            if(bytes>(ulong)(stream.Length-stream.Position)) throw new InvalidDataException("Truncated VMD section.");
            if(bytes>128*1024*1024){throw new InvalidDataException("VMD extension data is too large.");}
            if(records>0){stream.Position=begin;metadata[section.Item1]=Convert.ToBase64String(reader.ReadBytes(checked((int)bytes+4)));}
        }
        var ikKeys=new List<AnimationIKKey>();var visibility=new List<AnimationVisibilityKey>();var ikUnique=new HashSet<(string,uint)>();var visibilityUnique=new HashSet<uint>();
        if (stream.Position<stream.Length) {
            var switches=reader.ReadUInt32();
            if(switches>1_000_000){throw new InvalidDataException("Too many VMD switch frames.");}
            for(var i=0u;i<switches;++i) {
                var frame=reader.ReadUInt32();var shown=reader.ReadByte();var bones=reader.ReadUInt32();
                if(shown>1||!visibilityUnique.Add(frame)){throw new InvalidDataException("Invalid VMD visibility switch.");}
                visibility.Add(new(frame,shown!=0));
                if((ulong)bones*21>(ulong)(stream.Length-stream.Position)) throw new InvalidDataException("Truncated VMD IK section.");
                for(var bone=0u;bone<bones;++bone){
                    var name=Text(reader,20,encoding);var enabled=reader.ReadByte();
                    if(name.Length==0||enabled>1||!ikUnique.Add((name,frame))){throw new InvalidDataException("Invalid VMD IK switch.");}
                    ikKeys.Add(new(name,frame,enabled!=0));
                }
            }
            if(stream.Position!=stream.Length) throw new InvalidDataException("Unexpected trailing VMD data.");
        }
        return new(modelName,keys,metadata,30,weights,ikKeys,visibility);
    }

    private static AnimationCurves DecodeCurves(byte[] packed) {
        AnimationCurve Curve(int channel)=>new(packed[channel]/127f,packed[channel+4]/127f,packed[channel+8]/127f,packed[channel+12]/127f);
        return new(Curve(0),Curve(1),Curve(2),Curve(3));
    }
    private static byte[] EncodeCurves(AnimationCurves curves) {
        var bytes=new byte[64];AnimationCurve[] values=[curves.X,curves.Y,curves.Z,curves.Rotation];
        for(var block=0;block<4;++block)for(var channel=0;channel<4;++channel) {
            var curve=values[channel];var offset=block*16+channel;
            bytes[offset]=(byte)Math.Clamp(Math.Round(curve.X1*127),0,127);
            bytes[offset+4]=(byte)Math.Clamp(Math.Round(curve.Y1*127),0,127);
            bytes[offset+8]=(byte)Math.Clamp(Math.Round(curve.X2*127),0,127);
            bytes[offset+12]=(byte)Math.Clamp(Math.Round(curve.Y2*127),0,127);
        }
        return bytes;
    }

    /// @brief Explicit lossy-capability boundary: rejects scaling, unencodable names and frame-rate conversion collisions.
    internal static void WriteDocument(AnimationDocument document,string path) {
        if(document.Retargeting.Length>0){throw new NotSupportedException("VMD cannot retain the explicit retargeting map. Save as .animation.json.");}
        var encoding=LegacyEncoding();
        var modelName=document.Metadata.TryGetValue("vmd.modelName",out var name)?name:document.Name;
        var keys=document.Keys.Select(Key=>Key with {Number=checked((uint)Math.Round(Key.Number*30.0/document.FrameRate))}).ToArray();
        var unique=new HashSet<(string,uint)>();
        foreach(var key in keys) {
            if(key.Scale!=Vector3.One)throw new NotSupportedException("VMD cannot preserve scale tracks. Save as .animation.json.");
            if(!unique.Add((key.Bone,key.Number)))throw new NotSupportedException("VMD's 30 fps timebase would merge keys. Save as .animation.json.");
        }
        var temporary=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try {
            using(var stream=File.Create(temporary))using(var writer=new BinaryWriter(stream)) {
                void WriteText(string text,int length,Encoding codec) {
                    byte[] bytes;
                    try{bytes=codec.GetBytes(text);}catch(EncoderFallbackException failure){throw new NotSupportedException("VMD cannot encode this name; save as .animation.json.",failure);}
                    if(bytes.Length>length)throw new NotSupportedException("A name exceeds VMD's byte limit; save as .animation.json.");
                    writer.Write(bytes);writer.Write(new byte[length-bytes.Length]);
                }
                WriteText("Vocaloid Motion Data 0002",30,Encoding.ASCII);WriteText(modelName,20,encoding);
                writer.Write((uint)keys.Length);
                foreach(var key in keys) {
                    WriteText(key.Bone,15,encoding);writer.Write(key.Number);
                    writer.Write(key.Translation.X);writer.Write(key.Translation.Y);writer.Write(-key.Translation.Z);
                    writer.Write(-key.Rotation.X);writer.Write(-key.Rotation.Y);writer.Write(key.Rotation.Z);writer.Write(key.Rotation.W);
                    writer.Write(EncodeCurves(key.Curves));
                }
                var weightKeys=document.WeightKeys.Select(Key=>Key with{Number=checked((uint)Math.Round(Key.Number*30.0/document.FrameRate))}).ToArray();
                if(weightKeys.Select(Key=>(Key.Morph,Key.Number)).Distinct().Count()!=weightKeys.Length){throw new NotSupportedException("VMD's timebase merges morph keys.");}
                writer.Write((uint)weightKeys.Length);
                foreach(var key in weightKeys){WriteText(key.Morph,15,encoding);writer.Write(key.Number);writer.Write(key.Weight);}
                foreach(var section in new[]{("vmd.camera",61),("vmd.light",28),("vmd.shadow",9)}){
                    if(!document.Metadata.TryGetValue(section.Item1,out var encoded)){writer.Write(0u);continue;}
                    var bytes=Convert.FromBase64String(encoded);
                    if(bytes.Length<4||(ulong)BitConverter.ToUInt32(bytes)*((uint)section.Item2)+4!=(ulong)bytes.Length){throw new InvalidDataException("Invalid VMD extension shape.");}
                    writer.Write(bytes);
                }
                var frames=document.IKKeys.Select(Key=>Key.Number).Concat(document.VisibilityKeys.Select(Key=>Key.Number)).Distinct().Order().ToArray();
                if(frames.Select(Frame=>checked((uint)Math.Round(Frame*30.0/document.FrameRate))).Distinct().Count()!=frames.Length){throw new NotSupportedException("VMD's timebase merges switch frames.");}
                writer.Write((uint)frames.Length);
                foreach(var frame in frames){
                    writer.Write(checked((uint)Math.Round(frame*30.0/document.FrameRate)));writer.Write((byte)(document.EvaluateVisibility(frame)?1:0));
                    var switches=document.IKKeys.Where(Key=>Key.Number==frame).ToArray();writer.Write((uint)switches.Length);
                    foreach(var key in switches){WriteText(key.Bone,20,encoding);writer.Write((byte)(key.Enabled?1:0));}
                }
            }
            File.Move(temporary,path,true);
        }finally{if(File.Exists(temporary))File.Delete(temporary);}
    }

    /// @brief Writes an original six-second, FK-only greeting: lowered arms, right-hand wave, then rest.
    internal static void WriteExample(string path)
    {
        var encoding=LegacyEncoding();
        using var stream=File.Create(path);using var writer=new BinaryWriter(stream);
        void WriteText(string text,int length,Encoding codec){var bytes=codec.GetBytes(text);if(bytes.Length>length)throw new InvalidDataException("VMD name is too long.");writer.Write(bytes);writer.Write(new byte[length-bytes.Length]);}
        WriteText("Vocaloid Motion Data 0002",30,Encoding.ASCII);WriteText("初音ミク",20,encoding);
        uint[] frames=[0,30,60,75,90,105,120,135,150,180];
        string[] bones=["右腕","右ひじ","右手首","左腕","頭"];
        writer.Write((uint)(frames.Length*bones.Length));
        foreach(var bone in bones) foreach(var frame in frames) {
            var active=frame>=60&&frame<=135;
            var angle=bone switch {
                "右腕" => frame<=30||frame>=180?65f:frame>=60&&frame<=135?-65f:0,
                "左腕" => -65f,
                "右ひじ" => active?25f:10f,
                "右手首" => active?(frame%30==0?22f:-22f):0,
                "頭" => active?5f:0,
                _ => 0f
            };
            var axis=bone=="右手首"?Vector3.UnitX:bone=="右ひじ"?Vector3.UnitY:Vector3.UnitZ;
            var rotation=Quaternion.CreateFromAxisAngle(axis,angle*MathF.PI/180);
            WriteText(bone,15,encoding);writer.Write(frame);writer.Write(0f);writer.Write(0f);writer.Write(0f);
            writer.Write(rotation.X);writer.Write(rotation.Y);writer.Write(rotation.Z);writer.Write(rotation.W);
            var interpolation=new byte[64];
            for(var block=0;block<4;++block) for(var channel=0;channel<4;++channel) {
                interpolation[block*16+channel]=20;interpolation[block*16+channel+4]=20;
                interpolation[block*16+channel+8]=107;interpolation[block*16+channel+12]=107;
            }
            writer.Write(interpolation);
        }
        for(var i=0;i<5;++i)writer.Write(0u);
    }
}
