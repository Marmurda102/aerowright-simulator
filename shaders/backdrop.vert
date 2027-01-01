#version 460 core
// One big triangle that covers the whole picture.
out float vHeight;  // 0 at the bottom, 1 at the top

void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    vHeight = 0.5 + 0.5 * p.y;
    gl_Position = vec4(p, 0.0, 1.0);
}
