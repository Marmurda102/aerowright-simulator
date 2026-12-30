#version 460 core
// Plain shading: one light from the camera and a soft one from above.
in vec3 vWorldPos;
in vec3 vNormal;
in float vStress;

uniform vec3 uCameraPos;
uniform vec3 uViewDir;      // towards the viewer, when things don't get smaller with distance
uniform bool uPerspective;
uniform vec3 uSurfaceColor;
uniform bool uFlat;         // one plain colour
uniform vec4 uCut;          // cuts the model open: hides one side of a plane (all 0 = off)
uniform vec3 uCutColor;     // the inside, seen through the cut

out vec4 fragColor;

// The rainbow colours, blue to red ("Turbo", Mikhailov 2019). Panels.cpp has the same.
vec3 turbo(float x) {
    float r = 0.13572138 + x * (4.61539260 + x * (-42.66032258 + x * (132.13108234 + x * (-152.94239396 + x * 59.28637943))));
    float g = 0.09140261 + x * (2.19418839 + x * (4.84296658 + x * (-14.18503333 + x * (4.27729857 + x * 2.82956604))));
    float b = 0.10667330 + x * (12.64194608 + x * (-60.58204836 + x * (110.36276771 + x * (-89.90310912 + x * 27.34824973))));
    return clamp(vec3(r, g, b), 0.0, 1.0);
}

void main() {
    if (dot(uCut.xyz, vWorldPos) > uCut.w) discard;
    if (uFlat) {
        fragColor = vec4(uSurfaceColor, 1.0);
        return;
    }
    vec3 n = normalize(vNormal);
    vec3 v = uPerspective ? normalize(uCameraPos - vWorldPos) : uViewDir;
    bool inside = dot(n, v) < 0.0;
    if (inside) n = -n;  // the inside is lit too
    if (inside && uCut.xyz != vec3(0.0)) {
        fragColor = vec4(uCutColor, 1.0);  // one flat colour looks like solid material
        return;
    }

    vec3 sky = normalize(vec3(0.3, 0.2, 0.9));
    float head = max(dot(n, v), 0.0);
    float top = max(dot(n, sky), 0.0);
    float spec = pow(max(dot(reflect(-v, n), v), 0.0), 48.0);

    vec3 surface = vStress >= 0.0 ? turbo(0.10 + 0.82 * min(vStress, 1.0)) : uSurfaceColor;
    vec3 color = surface * (0.28 + 0.55 * head + 0.22 * top) + vec3(0.10) * spec;
    fragColor = vec4(color, 1.0);
}
