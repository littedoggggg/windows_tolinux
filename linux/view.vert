#version 450
layout(location=0) in vec4 position;
layout(location=1) in vec4 normalColor;
layout(location=2) in vec4 uvIn;
layout(location=0) out vec3 world;
layout(location=1) out vec3 normal;
layout(location=2) flat out vec3 albedo;
layout(location=3) out vec2 uv;
layout(location=4) noperspective out vec3 bary;
layout(push_constant) uniform Camera { mat4 vp; vec4 eye; } camera;
void main() {
    world=position.xyz;
    normal=normalColor.xyz;
    albedo=unpackUnorm4x8(uint(normalColor.w)).xyz;
    uv=uvIn.xy;
    uint k=uint(gl_VertexIndex)%3u;
    bary=vec3(k==0u?1:0,k==1u?1:0,k==2u?1:0);
    gl_Position=camera.vp*position;
}
