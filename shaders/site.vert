#version 410 core
// Site overlays (roads, pads, keep-out zones, cursor) and structures.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in float aScalar;
layout(location = 4) in vec4 aColor;

uniform mat4 uMVP;
uniform mat4 uModel;
uniform int uDraped;     // 1: geometry lies on the terrain and gets the terrain's z scaling
uniform float uZScale;

out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vColor;

void main() {
    vWorldPos = vec3(uModel * vec4(aPos, 1.0));
    if (uDraped == 1) vNormal = normalize(vec3(aNormal.xy, aNormal.z / uZScale));
    else vNormal = normalize(mat3(uModel) * aNormal);
    vColor = aColor;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
