#version 460 core
// Draws the air lines in the 3D tunnel. Each piece of a line is a thin strip that faces the
// viewer, equally wide on screen near and far.
layout(location = 0) in vec4 aFrom;  // where it starts, and when the air gets there
layout(location = 1) in vec4 aTo;
layout(location = 2) in vec2 aTint;  // the colour at each end, from -1 to 1
layout(location = 3) in vec2 aShow;  // 0 = see-through, 1 = solid, at each end

uniform mat4 uMvp;
uniform vec2 uHalfSize;  // half the picture's size [px]
uniform float uReach;    // half the strip's width [px]
uniform float uDistance; // from the viewer to the design

noperspective out vec2 vAt;  // along and across the piece [px]
flat out vec2 vTime;         // when the air reaches its start, and how long it takes per pixel
noperspective out float vTint;
noperspective out float vShow;
flat out float vNearness;    // 1 at the design's distance, less further away

void main() {
    vec4 a = uMvp * vec4(aFrom.xyz, 1.0), b = uMvp * vec4(aTo.xyz, 1.0);
    float ta = aFrom.w, tb = aTo.w;
    vec2 tint = aTint;
    const float kNear = 1e-4;
    if (a.w < kNear && b.w < kNear) {  // behind the viewer
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vAt = vec2(0.0);
        vTime = vec2(0.0);
        vNearness = 0.0;
        vTint = 0.0;
        vShow = 0.0;
        return;
    }
    if (a.w < kNear) {
        float f = (kNear - a.w) / (b.w - a.w);
        a = mix(a, b, f);
        ta = mix(ta, tb, f);
        tint.x = mix(tint.x, tint.y, f);
    } else if (b.w < kNear) {
        float f = (kNear - b.w) / (a.w - b.w);
        b = mix(b, a, f);
        tb = mix(tb, ta, f);
        tint.y = mix(tint.y, tint.x, f);
    }
    vec2 pa = a.xy / a.w * uHalfSize, pb = b.xy / b.w * uHalfSize;
    float len = max(length(pb - pa), 1e-3);
    vec2 along = length(pb - pa) > 1e-3 ? (pb - pa) / len : vec2(1.0, 0.0);
    vec2 across = vec2(-along.y, along.x);
    const vec2 kCorners[6] = vec2[6](vec2(0, -1), vec2(1, -1), vec2(1, 1), vec2(0, -1), vec2(1, 1), vec2(0, 1));
    vec2 corner = kCorners[gl_VertexID];
    vNearness = clamp(uDistance / max(0.5 * (a.w + b.w), kNear), 0.25, 1.15);
    vec4 end = corner.x > 0.5 ? b : a;
    vec2 p = (corner.x > 0.5 ? pb : pa) + across * corner.y * uReach;
    gl_Position = vec4(p / uHalfSize * end.w, end.z, end.w);
    vAt = vec2(corner.x * len, corner.y * uReach);
    vTime = vec2(ta, (tb - ta) / len);
    vTint = corner.x > 0.5 ? tint.y : tint.x;
    vShow = corner.x > 0.5 ? aShow.y : aShow.x;
}
