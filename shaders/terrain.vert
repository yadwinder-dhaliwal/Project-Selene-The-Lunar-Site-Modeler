#version 410 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in float aScalar;
layout(location = 4) in vec4 aColor;

uniform mat4 uMVP;
uniform mat4 uModel;     // vertical exaggeration (scale z)
uniform float uZScale;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out float vScalar;       // surface minus data, metres
out float vEdit;         // surface minus the original fit (cut < 0 < fill), metres
out float vHeight;       // unscaled height, for height colouring

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    // Scaling z by s transforms normals by diag(1, 1, 1/s) (inverse transpose), then renormalise.
    vNormal = normalize(vec3(aNormal.xy, aNormal.z / uZScale));
    vUV = aUV;
    vScalar = aScalar;
    vEdit = aColor.r;
    vHeight = aPos.z;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
