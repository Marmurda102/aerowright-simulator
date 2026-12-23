#version 460 core
noperspective in vec2 vAt;
flat in vec2 vTime;
flat in float vNearness;

uniform float uLine;     // half the line's width [px]
uniform float uDot;      // the moving dots' radius [px]
uniform float uSpacing;  // time between dots
uniform float uPhase;    // how far they have moved on

out vec4 fragColor;  // alpha = how much of the pixel is covered

void main() {
    float line = clamp(uLine + 0.5 - abs(vAt.y), 0.0, 1.0);
    float t = vTime.x + vAt.x * vTime.y;
    float toDot = (fract((t - uPhase) / uSpacing + 0.5) - 0.5) * uSpacing;
    float dotHere = clamp(uDot * vNearness + 0.5 - length(vec2(toDot / max(vTime.y, 1e-9), vAt.y)), 0.0, 1.0);
    float cover = max(line, dotHere);
    if (cover <= 0.0) discard;
    fragColor = vec4(mix(vec3(0.90, 0.84, 0.50), vec3(0.94, 0.95, 0.97), dotHere), cover);
}
