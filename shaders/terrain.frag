#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in float vScalar;
in float vHeight;

uniform vec3 uSunDir;      // unit vector toward the Sun
uniform vec3 uEye;
uniform float uAmbient;
uniform int uColorMode;    // 0 regolith grey, 1 height tint, 2 fit error
uniform float uZMin;
uniform float uZMax;
uniform float uErrorScale; // metres shown at full colour

out vec4 fragColor;

vec3 heightRamp(float t) {
    // deep shadow navy -> regolith grey -> warm highland
    vec3 a = vec3(0.10, 0.13, 0.25), b = vec3(0.55, 0.56, 0.60), c = vec3(0.93, 0.86, 0.70);
    return t < 0.5 ? mix(a, b, t * 2.0) : mix(b, c, t * 2.0 - 1.0);
}

vec3 errorRamp(float t) {
    // small error: cool blue, large error: gold -> red
    vec3 a = vec3(0.16, 0.30, 0.55), b = vec3(0.91, 0.69, 0.29), c = vec3(0.88, 0.25, 0.20);
    return t < 0.5 ? mix(a, b, t * 2.0) : mix(b, c, t * 2.0 - 1.0);
}

void main() {
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;

    vec3 albedo = vec3(0.62, 0.61, 0.58);
    if (uColorMode == 1) albedo = heightRamp(clamp((vHeight - uZMin) / max(uZMax - uZMin, 1e-6), 0.0, 1.0));
    if (uColorMode == 2) albedo = errorRamp(clamp(vScalar / uErrorScale, 0.0, 1.0));

    // Phong (Blinn) shading. Regolith is very matte, so the specular term is small.
    float diff = max(dot(n, uSunDir), 0.0);
    vec3 v = normalize(uEye - vWorldPos);
    vec3 h = normalize(uSunDir + v);
    float spec = pow(max(dot(n, h), 0.0), 24.0) * 0.08 * step(0.0, diff);
    vec3 sun = vec3(1.0, 0.97, 0.90);
    vec3 color = albedo * (uAmbient + diff * sun) + spec * sun;

    // Gentle gamma so the dark side keeps some detail.
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
