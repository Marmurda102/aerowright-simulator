#version 460 core
noperspective in vec2 vAt;
flat in vec2 vTime;
flat in float vNearness;
noperspective in float vTint;  // -1 slower than the wind, 0 the same, 1 faster
noperspective in float vShow;  // 0 = see-through, 1 = solid

uniform float uLine;     // half the line's width [px]
uniform float uDot;      // the moving dots' radius [px]
uniform float uSpacing;  // time between dots
uniform float uPhase;    // how far they have moved on

out vec4 fragColor;  // see-through where the line covers only part of the pixel

void main() {
    float line = clamp(uLine + 0.5 - abs(vAt.y), 0.0, 1.0);
    float t = vTime.x + vAt.x * vTime.y;
    float toDot = (fract((t - uPhase) / uSpacing + 0.5) - 0.5) * uSpacing;
    float dotHere = clamp(uDot * vNearness + 0.5 - length(vec2(toDot / max(vTime.y, 1e-9), vAt.y)), 0.0, 1.0);
    // Lines further away are fainter, which shows the depth.
    float cover = max(line, dotHere) * vShow * mix(0.35, 1.0, smoothstep(0.45, 1.0, vNearness));
    if (cover <= 0.0) discard;
    // The same colours as lineColour in src/ui/Panels.cpp.
    vec3 tint = mix(vec3(0.84, 0.86, 0.88), vTint < 0.0 ? vec3(0.16, 0.48, 1.0) : vec3(1.0, 0.40, 0.05), min(abs(vTint), 1.0));
    fragColor = vec4(mix(tint, vec3(1.0), 0.55 * dotHere), cover);
}
