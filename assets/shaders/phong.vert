#version 330 core

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
// Instanced path only (see Mesh::drawInstanced): per-instance model matrix and color.
layout(location = 3) in mat4 aInstanceModel;  // occupies locations 3..6
layout(location = 7) in vec4 aInstanceColor;
layout(location = 8) in vec4 aInstanceGlow;   // rgb = emissive, a = extra specular

uniform bool uInstanced;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;  // inverse-transpose of the model matrix's upper 3x3
uniform mat4 uView;
uniform mat4 uProj;
uniform mat4 uLightSpace;    // world -> shadow map clip space
uniform float uTime;
uniform float uSway;         // wind strength (vegetation)
uniform float uWave;         // wave height (water)
uniform int uSurface;        // 0 solid, 1 terrain, 2 water, 3 lava

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vTint;
out vec4 vGlow;
out vec4 vLightSpacePos;

void main() {
    mat4 model = uInstanced ? aInstanceModel : uModel;
    // Instances carry no normal matrix, so build it here. The cofactor matrix is
    // the inverse-transpose times the determinant (normals get re-normalized, so
    // the scale doesn't matter) and costs three cross products, not an inverse().
    mat3 m = mat3(model);
    mat3 normalMatrix = uInstanced ? mat3(cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1])) : uNormalMatrix;

    vec4 world = model * vec4(aPos, 1.0);
    // Wind: the higher a vertex sits inside its mesh, the further it moves.
    if (uSway > 0.0) {
        float gust = sin(uTime * 1.7 + world.x * 0.35 + world.z * 0.27) + 0.4 * sin(uTime * 4.1 + world.z);
        world.xz += vec2(1.0, 0.45) * gust * uSway * clamp(aPos.y + 0.5, 0.0, 1.0);
    }
    if (uSurface == 2)
        world.y += uWave * (0.035 * sin(world.x * 2.1 + uTime * 1.9) + 0.025 * sin(world.z * 2.7 - uTime * 2.3));
    vWorldPos = world.xyz;
    vNormal = normalMatrix * aNormal;
    vUV = aUV;
    vTint = uInstanced ? aInstanceColor : vec4(1.0);
    vGlow = uInstanced ? aInstanceGlow : vec4(0.0);
    vLightSpacePos = uLightSpace * world;
    gl_Position = uProj * uView * world;
}
