#version 460 core
// Lines: grid, edges, axes, wind arrow.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;

uniform mat4 uMvp;
uniform mat4 uModel;

out vec4 vColor;
out vec3 vWorldPos;

void main() {
    vColor = aColor;
    vWorldPos = vec3(uModel * vec4(aPosition, 1.0));
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
