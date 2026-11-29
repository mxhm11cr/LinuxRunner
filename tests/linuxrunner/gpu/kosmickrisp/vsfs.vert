#version 450
layout(location = 0, xfb_buffer = 0, xfb_offset = 0, xfb_stride = 16) out vec4 captured;
layout(location = 1) out vec3 color;
void main() {
    float i = float(gl_VertexIndex);
    captured = vec4(i, 2.0 * i, 3.0 * i, 1.0);
    color = vec3(0.0, 1.0, 0.0);
    vec2 p[3] = vec2[](vec2(-1,-1), vec2(3,-1), vec2(-1,3));
    gl_Position = vec4(p[gl_VertexIndex % 3], 0.0, 1.0);
}
