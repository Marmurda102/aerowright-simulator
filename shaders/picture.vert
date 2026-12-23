#version 460 core
// The tunnel's flat picture of the plane, and the wing on the home page.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aPressure;  // pressure coefficient

uniform mat4 uMvp;
uniform mat4 uModel;  // to the space the lights are in

out vec3 vPos;
out vec3 vNormal;
out float vPressure;

void main() {
    vPos = vec3(uModel * vec4(aPosition, 1.0));
    vNormal = mat3(uModel) * aNormal;
    vPressure = aPressure;
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
