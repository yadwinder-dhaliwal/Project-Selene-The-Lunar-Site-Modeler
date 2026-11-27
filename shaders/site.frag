#version 410 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;

uniform vec3 uSunDir;
uniform vec3 uEye;
uniform float uAmbient;
uniform vec4 uTint;        // rgb mixed in by a (e.g. red for violations)
uniform float uEmissive;   // 0 = fully lit, 1 = flat colour (always readable)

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

void main() {
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 albedo = mix(vColor.rgb, uTint.rgb, uTint.a);
    float diff = max(dot(n, uSunDir), 0.0);
    float sh = diff > 0.0 ? shadowFactor(vWorldPos, n) : 0.0;
    vec3 v = normalize(uEye - vWorldPos);
    vec3 h = normalize(uSunDir + v);
    float spec = pow(max(dot(n, h), 0.0), 32.0) * 0.25 * step(0.0, diff);
    vec3 sun = vec3(1.0, 0.97, 0.90);
    vec3 lit = albedo * (max(uAmbient, 0.08) + diff * sh * sun) + spec * sh * sun;
    vec3 color = mix(lit, albedo, uEmissive);
    fragColor = vec4(pow(color, vec3(1.0 / 2.2)), vColor.a);
}
