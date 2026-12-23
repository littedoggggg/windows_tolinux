#version 450
layout(std430,binding=0) readonly buffer Patches { vec4 p[]; };
void main() {
    uint i=uint(gl_VertexIndex);
    gl_Position=vec4(p[(i/16u)*17u+i%16u].xyz,1);
}
