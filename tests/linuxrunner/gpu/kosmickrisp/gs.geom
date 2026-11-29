#version 450
layout(points) in;
layout(points, max_vertices = 2) out;
layout(location = 0) in vec4 v_in[];
layout(location = 0, xfb_buffer = 0, xfb_offset = 0, xfb_stride = 16) out vec4 captured;
void main() {
    captured = v_in[0];            gl_Position = vec4(0, 0, 0, 1); EmitVertex();
    captured = v_in[0] + vec4(100); gl_Position = vec4(0, 0, 0, 1); EmitVertex();
}
