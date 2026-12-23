#version 450
layout(quads,fractional_even_spacing,ccw) in;
layout(std430,binding=0) readonly buffer Patches { vec4 p[]; };
layout(location=0) out vec3 world;
layout(location=3) out vec2 uv;
layout(location=4) noperspective out vec3 bary;
layout(location=5) flat out uint patchId;
layout(push_constant) uniform Camera { mat4 vp; vec4 eye; } camera;
vec4 basis(float t) {
    precise float s=1.0-t;
    precise vec4 w=vec4(s*s*s,3.0*s*t*s,3.0*t*s*t,t*t*t);
    return w;
}
vec3 wMul(vec4 w,vec3 a,vec3 b,vec3 c,vec3 d) {
    precise vec3 result=((w.x*a)+(w.y*b))+((w.z*c)+(w.w*d));
    return result;
}
void main() {
    uv=gl_TessCoord.xy;
    patchId=uint(gl_PrimitiveID);
    uint base=patchId*17u;
    precise vec4 U=basis(uv.x), V=basis(uv.y);
    precise vec3 a=wMul(U,p[base].xyz,p[base+1u].xyz,p[base+2u].xyz,p[base+3u].xyz);
    precise vec3 b=wMul(U,p[base+4u].xyz,p[base+5u].xyz,p[base+6u].xyz,p[base+7u].xyz);
    precise vec3 c=wMul(U,p[base+8u].xyz,p[base+9u].xyz,p[base+10u].xyz,p[base+11u].xyz);
    precise vec3 d=wMul(U,p[base+12u].xyz,p[base+13u].xyz,p[base+14u].xyz,p[base+15u].xyz);
    world=wMul(V,a,b,c,d);
    bary=vec3(1);
    gl_Position=camera.vp*vec4(world,1);
}
