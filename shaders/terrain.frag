#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in float vScalar;
in float vEdit;
in float vHeight;

uniform vec3 uSunDir;      // unit vector toward the Sun
uniform vec3 uEye;
uniform float uAmbient;
uniform int uColorMode;    // 0 regolith (or image), 1 height tint, 2 surface - data, 3 cut and fill
uniform float uZMin;
uniform float uZMax;
uniform float uErrorScale; // metres shown at full colour
uniform int uUseTexture;
uniform sampler2D uAlbedoTex;
uniform float uTexGain;
uniform float uEdgeFade;   // fraction of the terrain (in u, v) over which its border fades out; 0 = off
uniform int uEdgeRound;    // 1: fade to a circle around the centre instead of the square border

// Shadow map (sampler2DShadow does the depth compare; linear filtering gives 2x2 PCF per tap).
uniform int uShadows;
uniform sampler2DShadow uShadowMap;
uniform mat4 uLightVP;
uniform float uNormalOffset;
uniform float uShadowTexel;
uniform int uPcf;

out vec4 fragColor;

float shadowFactor(vec3 p, vec3 n) {
    if (uShadows == 0) return 1.0;
    vec4 lp = uLightVP * vec4(p + n * uNormalOffset, 1.0);
    vec3 s = lp.xyz / lp.w * 0.5 + 0.5;
    if (s.z >= 1.0) return 1.0;
    float sum = 0.0;
    int count = 0;
    for (int y = -uPcf; y <= uPcf; ++y)
        for (int x = -uPcf; x <= uPcf; ++x) {
            sum += texture(uShadowMap, vec3(s.xy + vec2(x, y) * uShadowTexel, s.z));
            ++count;
        }
    return sum / float(count);
}

vec3 heightRamp(float t) {
    // deep shadow navy -> regolith grey -> warm highland
    vec3 a = vec3(0.10, 0.13, 0.25), b = vec3(0.55, 0.56, 0.60), c = vec3(0.93, 0.86, 0.70);
    return t < 0.5 ? mix(a, b, t * 2.0) : mix(b, c, t * 2.0 - 1.0);
}

vec3 divergingRamp(float t) {
    // t in [-1, 1]: below (cut) blue, zero pale grey, above (fill) orange-red
    vec3 lo = vec3(0.16, 0.38, 0.85), mid = vec3(0.86, 0.86, 0.84), hi = vec3(0.90, 0.33, 0.14);
    return t < 0.0 ? mix(mid, lo, -t) : mix(mid, hi, t);
}

void main() {
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;

    vec3 albedo = vec3(0.62, 0.61, 0.58);
    if (uColorMode == 0 && uUseTexture == 1) albedo = texture(uAlbedoTex, vUV).rgb * uTexGain;
    if (uColorMode == 1) albedo = heightRamp(clamp((vHeight - uZMin) / max(uZMax - uZMin, 1e-6), 0.0, 1.0));
    if (uColorMode == 2) albedo = divergingRamp(clamp(vScalar / uErrorScale, -1.0, 1.0));
    if (uColorMode == 3) albedo = divergingRamp(clamp(vEdit / uErrorScale, -1.0, 1.0));

    // Phong (Blinn) shading. Regolith is very matte, so the specular term is small.
    float diff = max(dot(n, uSunDir), 0.0);
    float sh = diff > 0.0 ? shadowFactor(vWorldPos, n) : 0.0;
    vec3 v = normalize(uEye - vWorldPos);
    vec3 h = normalize(uSunDir + v);
    float spec = pow(max(dot(n, h), 0.0), 24.0) * 0.08 * step(0.0, diff);
    vec3 sun = vec3(1.0, 0.97, 0.90);
    // Analysis views stay readable in shadow: they get a higher floor of light.
    float floorLight = uColorMode >= 2 ? 0.35 : uAmbient;
    vec3 color = albedo * (floorLight + diff * sh * sun) + spec * sh * sun;

    // Fade the border of the terrain tile into the black sky, so it doesn't read as a floating square.
    if (uEdgeFade > 0.0) {
        float f;
        if (uEdgeRound == 1) {
            float r = length(vUV - 0.5) * 2.0;                    // 0 at the centre, 1 at the edge midpoints
            f = 1.0 - smoothstep(1.0 - 2.0 * uEdgeFade, 1.0, r);
        } else {
            float d = min(min(vUV.x, 1.0 - vUV.x), min(vUV.y, 1.0 - vUV.y));
            f = smoothstep(0.0, uEdgeFade, d);
        }
        color *= f;   // fade into the black sky
    }

    // Gentle gamma so the dark side keeps some detail.
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
