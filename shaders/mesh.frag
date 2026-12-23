#version 460 core
// Plain CAD-style shading: a headlight from the camera, a soft light from
// above, a little ambient. No textures, no effects.
in vec3 vWorldPos;
in vec3 vNormal;

uniform vec3 uCameraPos;
uniform vec3 uViewDir;      // towards the viewer, for the parallel (not perspective) view
uniform bool uPerspective;
uniform vec3 uSurfaceColor;
uniform bool uFlat;         // hidden-edges-removed: one plain colour
uniform vec4 uCut;          // section view: hides dot(xyz, position) > w (all 0 = off)
uniform vec3 uCutColor;     // the inside, seen through the cut

out vec4 fragColor;

void main() {
    if (dot(uCut.xyz, vWorldPos) > uCut.w) discard;
    if (uFlat) {
        fragColor = vec4(uSurfaceColor, 1.0);
        return;
    }
    vec3 n = normalize(vNormal);
    vec3 v = uPerspective ? normalize(uCameraPos - vWorldPos) : uViewDir;
    bool inside = dot(n, v) < 0.0;
    if (inside) n = -n;  // show inside faces too (e.g. looking into an open end)
    if (inside && uCut.xyz != vec3(0.0)) {
        fragColor = vec4(uCutColor, 1.0);  // one flat colour reads as solid material
        return;
    }

    vec3 sky = normalize(vec3(0.3, 0.2, 0.9));
    float head = max(dot(n, v), 0.0);
    float top = max(dot(n, sky), 0.0);
    float spec = pow(max(dot(reflect(-v, n), v), 0.0), 48.0);

    vec3 color = uSurfaceColor * (0.28 + 0.55 * head + 0.22 * top) + vec3(0.10) * spec;
    fragColor = vec4(color, 1.0);
}
