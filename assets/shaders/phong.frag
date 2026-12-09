#version 330 core

// Blinn-Phong lighting: one directional light (sun/moon) with shadow mapping,
// up to 8 point lights, emissive term and exponential-squared distance fog.
//
//   color = ambient + shadow * (diffuse + specular)_sun + sum(point lights) + emissive
//   diffuse  = albedo * lightColor * max(N.L, 0)                 (Lambert)
//   specular = specColor * lightColor * max(N.H, 0)^shininess    (Blinn: H = half-vector of L and V)

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vTint;
in vec4 vGlow;
in vec4 vLightSpacePos;

struct Material {
    vec3 diffuse;
    vec3 specular;
    float shininess;
    vec3 emissive;
    float alpha;
    float macroVariation;  // strength of the world-space color noise (0 = off)
    bool hasDiffuseMap;
    sampler2D diffuseMap;
};

struct DirLight {
    vec3 direction;      // direction light travels (sun -> ground)
    vec3 color;
    vec3 ambient;        // sky fill (from above)
    vec3 groundAmbient;  // bounce from the ground (from below)
};

struct PointLight {
    vec3 position;
    vec3 color;
    float radius;
};

#define MAX_POINT_LIGHTS 8

uniform Material uMaterial;
uniform DirLight uSun;
uniform vec3 uViewPos;
uniform float uTime;
uniform int uSurface;  // 0 solid, 1 terrain, 2 water, 3 lava
uniform vec3 uColorA, uColorB, uColorC, uColorD, uColorE;
uniform float uSnowLine;

uniform PointLight uPointLights[MAX_POINT_LIGHTS];
uniform int uNumPointLights;

uniform bool uShadowsEnabled;
uniform bool uSoftShadows;
uniform float uShadowBias;
uniform sampler2DShadow uShadowMap;

uniform bool uFogEnabled;
uniform float uFogDensity;
uniform vec3 uFogColor;

out vec4 FragColor;

// Returns 1 = fully lit, 0 = fully in shadow.
float shadowFactor(vec3 N, vec3 L) {
    // Perspective divide (a no-op for the orthographic light, kept for correctness),
    // then map from NDC [-1,1] to texture space [0,1].
    vec3 p = vLightSpacePos.xyz / vLightSpacePos.w;
    p = p * 0.5 + 0.5;
    if (p.z > 1.0) return 1.0;  // beyond the light's far plane

    // Slope-scaled bias: surfaces at grazing angles to the light need more bias
    // to avoid acne; surfaces facing the light need very little (less peter-panning).
    float bias = max(uShadowBias * 4.0 * (1.0 - dot(N, L)), uShadowBias);
    float ref = p.z - bias;

    if (!uSoftShadows) return texture(uShadowMap, vec3(p.xy, ref));

    // PCF (percentage-closer filtering): average the depth test over a 3x3
    // neighborhood for soft shadow edges. Each tap is already bilinearly
    // filtered by the hardware compare.
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float sum = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            sum += texture(uShadowMap, vec3(p.xy + vec2(x, y) * texel * 1.5, ref));
    return sum / 9.0;
}

// Smooth 2D value noise (hash at lattice points, smoothstep interpolation).
float hash2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash2(i), hash2(i + vec2(1, 0)), f.x), mix(hash2(i + vec2(0, 1)), hash2(i + vec2(1, 1)), f.x), f.y);
}

// Procedural "splatting": the ground color follows noise, height and slope.
vec3 terrainAlbedo(vec3 N) {
    vec2 p = vWorldPos.xz;
    float patches = valueNoise(p * 0.11) * 0.65 + valueNoise(p * 0.37) * 0.35;
    vec3 c = mix(uColorA, uColorB, smoothstep(0.38, 0.66, patches));
    // The grass texture only adds fine grain (divided by its average brightness).
    float grain = dot(texture(uMaterial.diffuseMap, vUV).rgb, vec3(1.0 / 3.0)) / 0.377;
    c *= mix(1.0, grain, 0.7) * (0.9 + 0.2 * valueNoise(p * 2.3));
    // Rock on steep slopes, then peaks (snow) high up.
    float h = vWorldPos.y + (valueNoise(p * 0.5) - 0.5) * 1.4;
    float rocky = smoothstep(0.10, 0.28, 1.0 - N.y);
    vec3 strata = uColorD * (0.85 + 0.3 * valueNoise(vec2(vWorldPos.y * 3.0, p.x * 0.1)));
    c = mix(c, strata, rocky);
    c = mix(c, uColorE, smoothstep(uSnowLine - 0.8, uSnowLine + 1.2, h) * (1.0 - rocky * 0.6));
    // Beaches and the river bed.
    c = mix(c, uColorC, smoothstep(-0.012, -0.045, vWorldPos.y));
    c *= 1.0 - 0.45 * smoothstep(-0.15, -0.8, vWorldPos.y);
    return c;
}

// Slope of the ripple height field, used to tilt the water normal.
vec2 ripples(vec2 p) {
    vec2 a = p * 1.3 + vec2(uTime * 0.35, uTime * 0.2);
    vec2 b = p * 2.9 - vec2(uTime * 0.28, uTime * 0.45);
    float e = 0.15;
    float h = valueNoise(a) + 0.5 * valueNoise(b);
    return vec2(valueNoise(a + vec2(e, 0)) + 0.5 * valueNoise(b + vec2(e, 0)) - h,
                valueNoise(a + vec2(0, e)) + 0.5 * valueNoise(b + vec2(0, e)) - h) / e;
}

vec3 blinnPhong(vec3 N, vec3 L, vec3 V, vec3 lightColor, vec3 albedo) {
    vec3 H = normalize(L + V);
    float NdotL = max(dot(N, L), 0.0);
    float spec = NdotL > 0.0 ? pow(max(dot(N, H), 0.0), uMaterial.shininess) : 0.0;
    return lightColor * (albedo * NdotL + (uMaterial.specular + vGlow.a) * spec);
}

void main() {
    vec3 albedo = uMaterial.diffuse * vTint.rgb;
    if (uMaterial.hasDiffuseMap) albedo *= texture(uMaterial.diffuseMap, vUV).rgb;
    if (uMaterial.macroVariation > 0.0) {
        // Large-scale color variation in world space (two octaves): breaks up the
        // visible repetition of a tiled texture across a big surface.
        float n = valueNoise(vWorldPos.xz * 0.06) * 0.65 + valueNoise(vWorldPos.xz * 0.21) * 0.35;
        albedo *= 1.0 + uMaterial.macroVariation * (n - 0.5) * vec3(1.1, 0.9, 1.2);
    }

    vec3 N = normalize(vNormal);  // re-normalize: interpolation shortens normals
    if (!gl_FrontFacing) N = -N;  // two-sided lighting for the few non-culled draws
    if (N.y < -0.9 && vWorldPos.y > -0.01) N = -N;  // undersides of grass blades
    if (uSurface == 1) albedo = terrainAlbedo(N);
    vec3 V = normalize(uViewPos - vWorldPos);
    vec3 L = normalize(-uSun.direction);

    // Hemisphere ambient: blend sky light (normal up) and ground bounce (normal
    // down). Cheap, and gives far more shape than one flat ambient color.
    vec3 ambient = mix(uSun.groundAmbient, uSun.ambient, N.y * 0.5 + 0.5);

    float shadow = uShadowsEnabled ? shadowFactor(N, L) : 1.0;
    vec3 color = ambient * albedo + shadow * blinnPhong(N, L, V, uSun.color, albedo);

    for (int i = 0; i < uNumPointLights; ++i) {
        vec3 toLight = uPointLights[i].position - vWorldPos;
        float d = length(toLight);
        // Smooth windowed falloff: 1 at the light, exactly 0 at the radius.
        float x = clamp(1.0 - (d * d) / (uPointLights[i].radius * uPointLights[i].radius), 0.0, 1.0);
        float atten = x * x;
        if (atten > 0.0) color += atten * blinnPhong(N, toLight / d, V, uPointLights[i].color, albedo);
    }

    color += uMaterial.emissive + vGlow.rgb;
    float alpha = uMaterial.alpha * vTint.a;
    float shore = vUV.x;  // liquid meshes store the distance from the shore here

    if (uSurface == 2) {  // water / ice: depth tint, rippled normal, fresnel, glints, foam
        vec2 slope = ripples(vWorldPos.xz);
        vec3 n = normalize(vec3(-slope.x * 0.22, 1.0, -slope.y * 0.22));
        vec3 body = mix(uColorA, uColorB, smoothstep(0.0, 1.4, shore));
        vec3 lit = body * (uSun.ambient + uSun.color * max(dot(n, L), 0.0) * (0.35 + 0.65 * shadow));
        float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, V), 0.0), 4.0);
        color = mix(lit, uFogColor * 1.05, clamp(fresnel, 0.0, 0.75));
        vec3 H = normalize(L + V);
        color += shadow * uSun.color * uMaterial.specular * pow(max(dot(n, H), 0.0), uMaterial.shininess) * 2.0;
        float foam = smoothstep(0.34, 0.02, shore + (valueNoise(vWorldPos.xz * 3.0 + uTime * 0.6) - 0.5) * 0.35);
        color = mix(color, vec3(0.9) * (uSun.ambient + uSun.color * 0.7), foam * 0.7);
        alpha = mix(alpha, 1.0, max(foam, fresnel));
    } else if (uSurface == 3) {  // lava: glowing cracks drifting under a dark crust
        vec2 p = vWorldPos.xz;
        float flow = valueNoise(p * 0.9 + vec2(uTime * 0.12, uTime * 0.3)) * 0.65 +
                     valueNoise(p * 2.6 - vec2(uTime * 0.2, uTime * 0.1)) * 0.35;
        float hot = smoothstep(0.40, 0.72, flow);
        color = mix(uColorB, uColorA, hot);
        color = mix(color, vec3(0.05, 0.02, 0.02), smoothstep(0.42, 0.28, flow));
        color *= 0.85 + 0.15 * sin(uTime * 2.0 + flow * 12.0);
    }

    if (uFogEnabled) {
        // Exponential-squared fog: stays clear nearby, thickens quickly with distance.
        float dist = length(uViewPos - vWorldPos);
        float f = exp(-pow(uFogDensity * dist, 2.0));
        color = mix(uFogColor, color, clamp(f, 0.0, 1.0));
    }

    FragColor = vec4(color, alpha);
}
