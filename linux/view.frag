#version 450
layout(location=0) in vec3 world;
layout(location=3) in vec2 uv;
layout(location=4) noperspective in vec3 bary;
layout(location=5) flat in uint patchId;
layout(std430,binding=0) readonly buffer Patches { vec4 p[]; };
layout(location=0) out vec4 color;
layout(push_constant) uniform Camera { mat4 vp; vec4 eye; } camera;

vec4 basis(float t) {
    float s=1.0-t;
    return vec4(s*s*s,3.0*s*t*s,3.0*t*s*t,t*t*t);
}
vec4 deriv(float t) {
    float s=1.0-t;
    return vec4(-s*s,s*s-2.0*t*s,2.0*t*s-t*t,t*t);
}
vec3 mul4(vec4 w,vec3 a,vec3 b,vec3 c,vec3 d) {
    return w.x*a+w.y*b+w.z*c+w.w*d;
}
// bicubicBezierNormal from common.hlsl, evaluated at the interpolated UV.
vec3 patchNormal(uint base,vec2 coord) {
    vec4 U=basis(coord.x), V=basis(coord.y);
    vec4 dU=deriv(coord.x), dV=deriv(coord.y);
    vec3 v[4],u[4];
    for(uint i=0u;i<4u;i++) {
        v[i]=mul4(V,p[base+i].xyz,p[base+4u+i].xyz,
                    p[base+8u+i].xyz,p[base+12u+i].xyz);
        uint r=base+4u*i;
        u[i]=mul4(U,p[r].xyz,p[r+1u].xyz,p[r+2u].xyz,p[r+3u].xyz);
    }
    vec3 du=mul4(dU,v[0],v[1],v[2],v[3]);
    vec3 dv=mul4(dV,u[0],u[1],u[2],u[3]);
    vec3 n=cross(du,dv);
    return length(n)>1e-20?normalize(n):vec3(0,1,0);
}
// hexEdge from PixelShader.hlsl.
float hexEdge(vec2 q) {
    const vec2 s=vec2(1.0,1.7320508);
    vec4 hC=floor(vec4(q,q-vec2(0.5,1.0))/s.xyxy)+0.5;
    vec4 h=vec4(q-hC.xy*s,q-(hC.zw+0.5)*s);
    vec2 v=dot(h.xy,h.xy)<dot(h.zw,h.zw)?h.xy:h.zw;
    v=abs(v);
    float r=max(dot(v,s*0.5),v.x);
    return 1.0-smoothstep(0.0,0.02,r-0.5+0.04);
}
float lightTerm(vec3 N,vec3 L,vec3 V) {
    L=normalize(L);
    float nl=clamp(dot(N,L),0.0,1.0), nv=clamp(dot(N,V),0.0,1.0);
    vec3 lp=L-N*nl, vp=V-N*nv;
    float gamma=max(0.0,dot(lp/max(length(lp),1e-6),vp/max(length(vp),1e-6)));
    float sigma2=0.25;
    float A=1.0-sigma2/(2.0*(sigma2+0.33));
    float B=0.45*sigma2/(sigma2+0.09);
    float diffuse=clamp(nl*(A+B*gamma*min(nl,nv)/max(max(nl,nv),1e-6)),0.0,1.0);
    float spec=pow(clamp(dot(reflect(-L,N),V),0.0,1.0),128.0);
    return diffuse+0.2*spec;
}
void main() {
    uint base=patchId*17u;
    vec3 N=patchNormal(base,uv), V=normalize(world-camera.eye.xyz);
    int flags=int(camera.eye.w);
    vec3 albedo=clamp(p[base+16u].xyz,0.18,0.95);
    if((flags&4)!=0) albedo=mix(vec3(0.35,0.35,1.0),albedo,hexEdge(uv*8.0));
    float l=0.2;
    l+=lightTerm(N,vec3(0,0.25,0),V);
    l+=lightTerm(N,vec3(0.965,0.15,0.258),V);
    l+=lightTerm(N,vec3(-0.258,-0.15,-0.965),V);
    l+=lightTerm(N,vec3(-0.707,-0.15,0.707),V);
    vec3 result=albedo*l;
    if((flags&2)!=0) {
        vec2 mask=smoothstep(vec2(0.4925),vec2(0.4945),abs(uv-0.5));
        result=mix(result,0.25*result,max(mask.x,mask.y));
    }
    if((flags&1)!=0) {
        if((flags&8)!=0) {
            vec2 grid=abs(fract(uv*16.0)-0.5);
            result*=1.0-smoothstep(0.45,0.5,max(grid.x,grid.y));
        }
        vec3 delta=0.75*fwidth(bary);
        vec3 w=smoothstep(delta,2.0*delta+vec3(1e-6),bary);
        result*=min(w.x,min(w.y,w.z));
    }
    color=vec4(result,1);
}
