#version 460 core
// The tunnel's grey background, lighter at the top. Panels.cpp has the same for the flat pictures.
in float vHeight;
out vec4 fragColor;

void main() {
    // A little noise, too small to see, keeps the change from light to dark free of bands.
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    fragColor = vec4(mix(vec3(33.0, 36.0, 42.0), vec3(74.0, 78.0, 86.0), vHeight) / 255.0 + noise / 255.0, 1.0);
}
