#version 450
layout(location=0) in vec3 world;
layout(location=1) in vec3 normal;
layout(location=2) flat in vec3 albedo;
layout(location=3) in vec2 uv;
layout(location=4) noperspective in vec3 bary;
layout(location=0) out vec4 color;
layout(push_constant) uniform Camera { mat4 vp; vec4 eye; } camera;
float lightTerm(vec3 N,vec3 L,vec3 V) {
    L=normalize(L);
    float nl=max(dot(N,L),0.0), nv=max(dot(N,V),0.0);
    vec3 lp=L-N*nl, vp=V-N*nv;
    float gamma=max(0.0,dot(lp/max(length(lp),1e-6),vp/max(length(vp),1e-6)));
    float sigma2=0.25;
    float A=1.0-sigma2/(2.0*(sigma2+0.33));
    float B=0.45*sigma2/(sigma2+0.09);
    float diffuse=clamp(nl*(A+B*gamma*min(nl,nv)/max(max(nl,nv),1e-6)),0.0,1.0);
    float spec=pow(max(dot(reflect(-L,N),V),0.0),128.0);
    return diffuse+0.2*spec;
}
void main() {
    vec3 N=normalize(normal), V=normalize(world-camera.eye.xyz);
    float l=0.2;
    l+=lightTerm(N,vec3(0,0.25,0),V);
    l+=lightTerm(N,vec3(0.965,0.15,0.258),V);
    l+=lightTerm(N,vec3(-0.258,-0.15,-0.965),V);
    l+=lightTerm(N,vec3(-0.707,-0.15,0.707),V);
    int flags=int(camera.eye.w);
    vec3 base=albedo;
    if((flags&4)!=0) {
        vec2 cell=fract(uv*16.0);
        base*=mix(0.65,1.0,mod(floor(uv.x*16.0)+floor(uv.y*16.0),2.0));
    }
    vec3 result=base*l;
    if((flags&2)!=0) {
        vec2 d=abs(uv-0.5);
        result*=mix(1.0,0.25,smoothstep(0.4925,0.4945,max(d.x,d.y)));
    }
    if((flags&1)!=0) {
        if((flags&8)!=0) {
            vec2 grid=abs(fract(uv*16.0)-0.5);
            result*=1.0-smoothstep(0.45,0.5,max(grid.x,grid.y));
        }
        vec3 w=smoothstep(vec3(0),max(fwidth(bary)*1.5,vec3(1e-6)),bary);
        result*=min(w.x,min(w.y,w.z));
    }
    color=vec4(result,1);
}

