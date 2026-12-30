#version 460 core
// The surface of the model.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aStress;  // stress, as a share of what breaks it; below 0 = plain

uniform mat4 uMvp;
uniform mat4 uModel;

out vec3 vWorldPos;
out vec3 vNormal;
out float vStress;

void main() {
    vWorldPos = vec3(uModel * vec4(aPosition, 1.0));
    vStress = aStress;
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
