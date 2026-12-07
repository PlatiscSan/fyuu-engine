using System.Numerics;

namespace FyuuStudio.Runtime;

/// @brief Camera-space projection and constrained pose geometry using Runtime's +Z-forward, +Y-down camera convention.
internal static class PoseGeometry {
    internal static unsafe bool Project(Vector3 world,FyuuCamera camera,Vector2 size,out Vector2 screen) {
        var position=Vector3.Transform(world-new Vector3(camera.Position[0],camera.Position[1],camera.Position[2]),
            Quaternion.Conjugate(new(camera.Rotation[0],camera.Rotation[1],camera.Rotation[2],camera.Rotation[3])));
        screen=default;
        if(size.X<=0||size.Y<=0||position.Z<camera.NearPlane||position.Z>camera.FarPlane){return false;}
        var scale=camera.Projection==0?size.Y/(2*MathF.Tan(camera.VerticalFieldOfView/2)*position.Z):size.Y/camera.OrthographicVerticalSize;
        screen=size/2+new Vector2(position.X,position.Y)*scale;
        return float.IsFinite(screen.X)&&float.IsFinite(screen.Y);
    }
    /// @brief Builds the same perspective or orthographic camera ray for constrained translation and rotation.
    internal static unsafe bool CameraRay(Vector2 screen,FyuuCamera camera,Vector2 size,out Vector3 origin,out Vector3 direction) {
        origin=direction=default;if(size.X<=0||size.Y<=0){return false;}
        var rotation=new Quaternion(camera.Rotation[0],camera.Rotation[1],camera.Rotation[2],camera.Rotation[3]);
        origin=new Vector3(camera.Position[0],camera.Position[1],camera.Position[2]);
        var scale=camera.Projection==0?2*MathF.Tan(camera.VerticalFieldOfView/2)/size.Y:camera.OrthographicVerticalSize/size.Y;
        var offset=(screen-size/2)*scale;
        if(camera.Projection==0){direction=Vector3.Transform(new Vector3(offset,1),rotation);}
        else {origin+=Vector3.Transform(new Vector3(offset,0),rotation);direction=Vector3.Transform(Vector3.UnitZ,rotation);}
        return true;
    }
    /// @brief Intersects the cursor ray with a World plane; parallel rays cannot begin a stable rotation gesture.
    internal static bool PlanePoint(Vector2 screen,FyuuCamera camera,Vector2 size,Vector3 center,Vector3 normal,out Vector3 point) {
        point=default;if(!CameraRay(screen,camera,size,out var origin,out var direction)){return false;}
        var denominator=Vector3.Dot(direction,normal);if(MathF.Abs(denominator)<1e-5f){return false;}
        var t=Vector3.Dot(center-origin,normal)/denominator;if(t<0){return false;}
        point=origin+direction*t;return float.IsFinite(point.X)&&float.IsFinite(point.Y)&&float.IsFinite(point.Z);
    }
    /// @brief Solves the closest point on a World axis, preserving perspective depth instead of approximating pixels per unit.
    internal static bool AxisParameter(Vector2 screen,FyuuCamera camera,Vector2 size,Vector3 center,Vector3 axis,out float parameter) {
        parameter=0;if(!CameraRay(screen,camera,size,out var origin,out var ray)){return false;}
        var a=Vector3.Dot(axis,axis);var b=Vector3.Dot(axis,ray);var c=Vector3.Dot(ray,ray);
        var denominator=a*c-b*b;if(a<1e-12f||denominator<1e-6f*a*c){return false;}
        var offset=center-origin;var d=Vector3.Dot(axis,offset);var e=Vector3.Dot(ray,offset);
        parameter=(b*e-c*d)/denominator;
        return float.IsFinite(parameter)&&(a*e-b*d)/denominator>=0;
    }
    internal static float SegmentDistance(Vector2 point,Vector2 start,Vector2 end) {
        var line=end-start;var length=line.LengthSquared();
        return Vector2.Distance(point,start+line*(length<1e-8f?0:Math.Clamp(Vector2.Dot(point-start,line)/length,0,1)));
    }
    internal static float Angle(Vector3 start,Vector3 end,Vector3 normal) =>
        MathF.Atan2(Vector3.Dot(normal,Vector3.Cross(start,end)),Vector3.Dot(start,end));
}
