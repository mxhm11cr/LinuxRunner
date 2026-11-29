#version 450
layout(location = 0) out vec4 v_out;
void main() { float i = float(gl_VertexIndex); v_out = vec4(i, 2.0 * i, 3.0 * i, 1.0); gl_Position = vec4(0, 0, 0, 1); gl_PointSize = 1.0; }
