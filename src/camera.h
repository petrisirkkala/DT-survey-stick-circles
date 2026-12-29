#pragma once
// Dirt Town 8bc760ee0dcf. Render camera position and unit forward,
// vertical field of view from the active camera settings.
struct Camera {double x,y,z; float fx,fy,fz,fov;};
bool readCamera(uintptr_t site,Camera& c){
    __try {
        const auto p=site+149984;
        c={field<double>(p,0),field<double>(p,8),field<double>(p,16),
           field<float>(p,32),field<float>(p,36),field<float>(p,40),
           field<float>(site,220392)};
        double length=c.fx*c.fx+c.fy*c.fy+c.fz*c.fz;
        return fabs(c.x)<1e5 && fabs(c.y)<1e4 && fabs(c.z)<1e5 &&
               fabs(length-1)<.02 && c.fov>10 && c.fov<150;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
