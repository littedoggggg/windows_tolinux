#version 450
layout(vertices=16) out;
layout(std430,binding=5) readonly buffer Scene { mat4 vp; vec4 eye; vec4 forward; vec4 settings; } scene;
float eps(vec3 p) {return scene.settings.x*max(0.001,abs(dot(p-scene.eye.xyz,scene.forward.xyz)));}
void main() {
    uint i=uint(gl_InvocationID);
    gl_out[gl_InvocationID].gl_Position=gl_in[gl_InvocationID].gl_Position;
    if(i!=0u) return;
    vec3 c[16]; for(int k=0;k<16;k++) c[k]=gl_in[k].gl_Position.xyz;
    bool left=true,right=true,bottom=true,top=true,nearOut=true,farOut=true;
    for(int k=0;k<16;k++) {
        vec4 q=scene.vp*vec4(c[k],1);
        left=left && q.x< -q.w; right=right && q.x>q.w;
        bottom=bottom && q.y< -q.w; top=top && q.y>q.w;
        nearOut=nearOut && q.z<0; farOut=farOut && q.z>q.w;
    }
    if(left || right || bottom || top || nearOut || farOut) {
        for(int k=0;k<4;k++) gl_TessLevelOuter[k]=0;
        gl_TessLevelInner[0]=0; gl_TessLevelInner[1]=0; return;
    }
    if(scene.settings.z>0.5) {
        for(int k=0;k<4;k++) gl_TessLevelOuter[k]=64;
        gl_TessLevelInner[0]=64;gl_TessLevelInner[1]=64;return;
    }
    float mu[4],mv[4],muv=0;
    for(int j=0;j<4;j++) {
        int r=4*j;
        mu[j]=6.0*max(length(c[r]+c[r+2]-2*c[r+1]),length(c[r+1]+c[r+3]-2*c[r+2]));
        mv[j]=6.0*max(length(c[j]+c[j+8]-2*c[j+4]),length(c[j+4]+c[j+12]-2*c[j+8]));
    }
    for(int j=0;j<3;j++) for(int k=0;k<3;k++)
        muv=max(muv,9.0*length(c[4*j+k]-c[4*j+k+1]-c[4*j+k+4]+c[4*j+k+5]));
    float m= max(max(mu[0],mu[1]),max(mu[2],mu[3]));
    float n= max(max(mv[0],mv[1]),max(mv[2],mv[3]));
    float ce=8.0*eps((c[5]+c[6]+c[9]+c[10])*0.25);
    gl_TessLevelOuter[0]=clamp(sqrt(mv[0]/max(8.0*eps((c[12]+c[0])*0.5),1e-20)),1,64);
    gl_TessLevelOuter[1]=clamp(sqrt(mu[0]/max(8.0*eps((c[0]+c[3])*0.5),1e-20)),1,64);
    gl_TessLevelOuter[2]=clamp(sqrt(mv[3]/max(8.0*eps((c[3]+c[15])*0.5),1e-20)),1,64);
    gl_TessLevelOuter[3]=clamp(sqrt(mu[3]/max(8.0*eps((c[15]+c[12])*0.5),1e-20)),1,64);
    gl_TessLevelInner[0]=clamp(sqrt((m+muv)/max(ce,1e-20)),1,64);
    gl_TessLevelInner[1]=clamp(sqrt((n+muv)/max(ce,1e-20)),1,64);
}