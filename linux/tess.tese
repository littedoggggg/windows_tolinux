#version 450
layout(quads,fractional_even_spacing,ccw) in;
layout(std430,binding=0) readonly buffer Patches { vec4 p[]; };
layout(location=0) out vec3 world;
layout(location=1) out vec3 normal;
layout(location=2) flat out vec3 albedo;
layout(location=3) out vec2 uv;
layout(location=4) noperspective out vec3 bary;
layout(push_constant) uniform Camera { mat4 vp; vec4 eye; } camera;
vec4 basis(float t) {float s=1-t;return vec4(s*s*s,3*t*s*s,3*t*t*s,t*t*t);}
vec4 deriv(float t) {float s=1-t;return vec4(-s*s,s*s-2*t*s,2*t*s-t*t,t*t);}
void main() {
    uv=gl_TessCoord.xy;
    vec4 a=basis(uv.x),b=basis(uv.y),da=deriv(uv.x),db=deriv(uv.y);
    vec3 pos=vec3(0),du=vec3(0),dv=vec3(0);
    uint base=uint(gl_PrimitiveID)*17u;
    for(uint j=0;j<4;j++) for(uint i=0;i<4;i++) {
        vec3 q=p[base+j*4u+i].xyz;
        pos+=q*a[i]*b[j];du+=q*da[i]*b[j];dv+=q*a[i]*db[j];
    }
    world=pos;
    vec3 n=cross(du,dv);normal=length(n)>1e-20?normalize(n):vec3(0,1,0);
    albedo=clamp(p[base+16u].xyz,0.18,0.95);
    bary=vec3(1);
    gl_Position=camera.vp*vec4(pos,1);
}
