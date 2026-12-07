using System.Numerics;

namespace FyuuStudio.Runtime;

/// @brief Sparse global height samples shared by all chunks; untouched terrain is implicitly flat.
internal sealed record TerrainSource(int Samples,float Size,Dictionary<long,float> Heights) {
    internal const int LoadRadius=2;
    internal float Step=>Size/(Samples-1);
    internal static long Key(int x,int y)=>((long)x<<32)|(uint)y;
    /// @brief Unpacks individual height-sample coordinates.
    internal static (int X,int Y) Coordinates(long key)=>((int)(key>>32),unchecked((int)key));
    internal void Validate(){
        if(Samples is <3 or >257||Samples%2==0||!float.IsFinite(Size)||Size<=0||!float.IsFinite(Step)||Step<=0||Heights is null||Heights.Any(Sample=>!float.IsFinite(Sample.Value)||Sample.Value==0||MathF.Abs(Sample.Value)>4096||Math.Abs((long)Coordinates(Sample.Key).X)>int.MaxValue-1024||Math.Abs((long)Coordinates(Sample.Key).Y)>int.MaxValue-1024)){
            throw new InvalidDataException("Invalid chunked terrain height field.");
        }
    }
    internal TerrainSource Copy()=>new(Samples,Size,new(Heights));
    internal float Height(int x,int y)=>Heights.GetValueOrDefault(Key(x,y));
    internal void SetHeight(long key,float value){if(value==0){Heights.Remove(key);}else{Heights[key]=value;}}
    /// @brief Returns the square center containing a position; the returned value is a position in the source coordinate frame.
    internal Vector2 CenterAt(Vector2 point){
        var center=new Vector2((float)(Math.Floor((double)point.X/Size+.5)*Size),(float)(Math.Floor((double)point.Y/Size+.5)*Size));
        if(!float.IsFinite(center.X)||!float.IsFinite(center.Y)||center.X+Size==center.X||center.Y+Size==center.Y){throw new ArgumentOutOfRangeException(nameof(point));}
        return center;
    }
    internal Vector3 Vertex(int x,int y)=>new(x*Step,y*Step,Height(x,y));
    /// @brief Samples the actual cell triangles across chunk boundaries, without allocating flat tiles.
    internal float HeightAt(Vector2 point){
        var x=point.X/Step;var y=point.Y/Step;
        if(!float.IsFinite(x)||!float.IsFinite(y)||MathF.Abs(x)>int.MaxValue-1024f||MathF.Abs(y)>int.MaxValue-1024f){throw new ArgumentOutOfRangeException(nameof(point));}
        var column=(int)MathF.Floor(x);var row=(int)MathF.Floor(y);var u=x-column;var v=y-row;
        var a=Height(column,row);var b=Height(column+1,row);var c=Height(column,row+1);var d=Height(column+1,row+1);
        return u>=v?a+(b-a)*u+(d-b)*v:a+(d-c)*u+(c-a)*v;
    }
    /// @brief Applies each sample once; smoothing reads neighbors across chunk borders from one snapshot.
    internal void Stamp(Vector2 center,float radius,float amount,bool smooth){
        if(!float.IsFinite(center.X)||!float.IsFinite(center.Y)||!float.IsFinite(radius)||radius<=0||!float.IsFinite(amount)){throw new ArgumentOutOfRangeException(nameof(radius));}
        var previous=smooth?new Dictionary<long,float>(Heights):Heights;
        var minX=checked((int)MathF.Floor((center.X-radius)/Step));var maxX=checked((int)MathF.Ceiling((center.X+radius)/Step));
        var minY=checked((int)MathF.Floor((center.Y-radius)/Step));var maxY=checked((int)MathF.Ceiling((center.Y+radius)/Step));
        for(var y=minY;y<=maxY;++y){for(var x=minX;x<=maxX;++x){
            var distance=Vector2.Distance(center,new(x*Step,y*Step))/radius;if(distance>=1){continue;}
            var falloff=1-distance*distance;falloff*=falloff;var key=Key(x,y);var height=previous.GetValueOrDefault(key);var target=height+amount*falloff;
            if(smooth){var sum=0f;for(var dy=-1;dy<=1;++dy){for(var dx=-1;dx<=1;++dx){sum+=previous.GetValueOrDefault(Key(x+dx,y+dy));}}target=float.Lerp(height,sum/9,Math.Clamp(MathF.Abs(amount)*falloff,0,1));}
            SetHeight(key,Math.Clamp(target,-4096,4096));
        }}
    }
    /// @brief Includes both owners of shared edge samples and all four owners of shared corner samples.
    internal IEnumerable<Vector2> SampleChunks(long key){
        var (x,y)=Coordinates(key);var cells=Samples-1;var half=cells/2;
        var center=new Vector2((float)(Math.Floor((x+(double)half)/cells)*Size),(float)(Math.Floor((y+(double)half)/cells)*Size));
        yield return center;
        if((x+half)%cells==0){yield return CenterAt(center-new Vector2(Size,0));}
        if((y+half)%cells==0){yield return CenterAt(center-new Vector2(0,Size));}
        if((x+half)%cells==0&&(y+half)%cells==0){yield return CenterAt(center-new Vector2(Size,Size));}
    }
    /// @brief Generates one temporary tile; adjacent tiles read bit-identical global edge positions.
    internal float[] Positions(Vector2 center){
        var result=new float[Samples*Samples*3];var cells=Samples-1;
        var firstX=checked((int)Math.Round((double)center.X/Step)-cells/2);var firstY=checked((int)Math.Round((double)center.Y/Step)-cells/2);
        for(var y=0;y<Samples;++y){for(var x=0;x<Samples;++x){var vertex=Vertex(checked(firstX+x),checked(firstY+y));var i=(y*Samples+x)*3;result[i]=vertex.X;result[i+1]=vertex.Y;result[i+2]=vertex.Z;}}
        return result;
    }
    /// @brief Traverses ray-crossed grid cells in the camera's resident region, including negative coordinates.
    internal bool Hit(Vector3 origin,Vector3 direction,Vector2 cameraPosition,out Vector3 point){
        point=default;var center=CenterAt(cameraPosition);var minimum=center-new Vector2((LoadRadius+.5f)*Size);var maximum=minimum+new Vector2((LoadRadius*2+1)*Size);
        var start=0f;var end=float.PositiveInfinity;
        bool Clip(float value,float delta,float low,float high){if(MathF.Abs(delta)<1e-8f){return value>=low&&value<=high;}var a=(low-value)/delta;var b=(high-value)/delta;if(a>b){(a,b)=(b,a);}start=Math.Max(start,a);end=Math.Min(end,b);return start<=end;}
        if(!Clip(origin.X,direction.X,minimum.X,maximum.X)||!Clip(origin.Y,direction.Y,minimum.Y,maximum.Y)||!Clip(origin.Z,direction.Z,-4096,4096)){return false;}
        var position=origin+direction*(start+1e-5f);var x=(int)MathF.Floor(position.X/Step);var y=(int)MathF.Floor(position.Y/Step);
        var dx=Math.Sign(direction.X);var dy=Math.Sign(direction.Y);var deltaX=dx==0?float.PositiveInfinity:Step/MathF.Abs(direction.X);var deltaY=dy==0?float.PositiveInfinity:Step/MathF.Abs(direction.Y);
        var nextX=dx==0?float.PositiveInfinity:((dx>0?x+1:x)*Step-origin.X)/direction.X;var nextY=dy==0?float.PositiveInfinity:((dy>0?y+1:y)*Step-origin.Y)/direction.Y;
        var closest=float.PositiveInfinity;
        void Triangle(Vector3 a,Vector3 b,Vector3 c){
            var edge=b-a;var other=c-a;var p=Vector3.Cross(direction,other);var determinant=Vector3.Dot(edge,p);if(MathF.Abs(determinant)<1e-8f){return;}
            var inverse=1/determinant;var offset=origin-a;var u=Vector3.Dot(offset,p)*inverse;if(u<0||u>1){return;}var q=Vector3.Cross(offset,edge);var v=Vector3.Dot(direction,q)*inverse;if(v<0||u+v>1){return;}
            var t=Vector3.Dot(other,q)*inverse;if(t>=Math.Max(0,start-1e-4f)&&t<=end&&t<closest){closest=t;}
        }
        var budget=2*(LoadRadius*2+1)*(Samples-1)+8;
        for(var cell=0;cell<budget;++cell){
            var a=Vertex(x,y);var b=Vertex(x+1,y);var c=Vertex(x,y+1);var d=Vertex(x+1,y+1);Triangle(a,b,d);Triangle(a,d,c);
            var next=Math.Min(nextX,nextY);if(float.IsFinite(closest)&&closest<=next+1e-4f){point=origin+direction*closest;return true;}if(next>end||!float.IsFinite(next)){break;}
            if(nextX<=nextY){x+=dx;nextX+=deltaX;}else{y+=dy;nextY+=deltaY;}
        }
        return false;
    }
}
