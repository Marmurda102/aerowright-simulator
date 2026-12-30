#version 460 core
in vec4 vColor;
in vec3 vWorldPos;

uniform bool uUseVertexColor;
uniform vec4 uColor;
uniform vec3 uFadeCentre;
uniform float uFadeRadius;  // how far the lines reach before they fade away (0 = never)
uniform vec4 uCut;          // cuts the model open: hides one side of a plane (all 0 = off)

out vec4 fragColor;

void main() {
    if (dot(uCut.xyz, vWorldPos) > uCut.w) discard;
    vec4 c = uUseVertexColor ? vColor : uColor;
    if (uFadeRadius > 0.0) {
        float d = length(vWorldPos.xy - uFadeCentre.xy);
        c.a *= 1.0 - smoothstep(uFadeRadius * 0.45, uFadeRadius, d);
    }
    if (c.a <= 0.001) discard;
    fragColor = c;
}
