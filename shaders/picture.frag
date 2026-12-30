#version 460 core
in vec3 vPos;
in vec3 vNormal;
in float vPressure;

uniform int uMode;          // 0 = plain grey model, 1 = coloured by pressure, 2 = dark stealth skin, 3 = coloured by stress
uniform vec3 uLight;        // towards the light
uniform vec3 uEye;          // the viewer: a direction (0 and 1) or a place (2)
uniform float uLowest;      // the pressure drawn in full blue

out vec4 fragColor;

// The rainbow colours, blue to red ("Turbo", Mikhailov 2019). Panels.cpp has the same.
vec3 turbo(float x) {
    float r = 0.13572138 + x * (4.61539260 + x * (-42.66032258 + x * (132.13108234 + x * (-152.94239396 + x * 59.28637943))));
    float g = 0.09140261 + x * (2.19418839 + x * (4.84296658 + x * (-14.18503333 + x * (4.27729857 + x * 2.82956604))));
    float b = 0.10667330 + x * (12.64194608 + x * (-60.58204836 + x * (110.36276771 + x * (-89.90310912 + x * 27.34824973))));
    return clamp(vec3(r, g, b), 0.0, 1.0);
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 v = uMode == 2 ? normalize(uEye - vPos) : uEye;
    if (dot(n, v) < 0.0) n = -n;  // the side we see
    float diffuse = max(dot(n, uLight), 0.0);
    if (uMode == 1) {
        // Green = the same pressure as the air outside, blue = suction, red = push.
        float t = vPressure < 0.0 ? 0.5 - 0.46 * min(vPressure / min(uLowest, -1e-4), 1.0) : 0.5 + 0.46 * min(vPressure, 1.0);
        fragColor = vec4(turbo(t) * (0.62 + 0.38 * diffuse), 1.0);
    } else if (uMode == 3 && vPressure >= 0.0) {
        fragColor = vec4(turbo(0.10 + 0.82 * min(vPressure, 1.0)) * (0.62 + 0.38 * diffuse), 1.0);  // the same as stressColour in Panels.cpp
    } else if (uMode == 2) {
        float sky = 0.5 + 0.5 * n.z;
        float spec = pow(max(dot(n, normalize(uLight + v)), 0.0), 40.0);
        fragColor = vec4(vec3(0.16, 0.18, 0.22) + vec3(0.22, 0.23, 0.25) * diffuse + vec3(0.10, 0.11, 0.14) * sky + 0.35 * spec, 1.0);
    } else {
        float g = (0.34 + 0.62 * diffuse) * 0.87;
        fragColor = vec4(g, g + 0.012, g + 0.031, 1.0);
    }
}
