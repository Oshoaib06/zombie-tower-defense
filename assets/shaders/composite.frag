#version 330 core

// Final pass: add bloom to the HDR scene, apply exposure, tone map to [0,1],
// then a light color grade (contrast + saturation) and a vignette.

in vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform bool uBloomEnabled;
uniform float uBloomIntensity;
uniform bool uToneMapping;
uniform float uExposure;
uniform float uVignette;    // 0 = off
uniform float uSaturation;  // 1 = unchanged
uniform float uContrast;    // 1 = unchanged
out vec4 FragColor;

// ACES filmic curve (Narkowicz 2015 fit): compresses highlights smoothly
// instead of clipping them, keeping color in bright areas.
vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(uScene, vUV).rgb;
    if (uBloomEnabled) hdr += texture(uBloom, vUV).rgb * uBloomIntensity;
    vec3 color = uToneMapping ? aces(hdr * uExposure) : clamp(hdr, 0.0, 1.0);

    // Grade: saturation around the luma, contrast around mid-grey.
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, uSaturation);
    color = clamp((color - 0.5) * uContrast + 0.5, 0.0, 1.0);

    // Vignette: darken toward the corners to pull the eye to the center.
    vec2 d = vUV - 0.5;
    float v = smoothstep(0.85, 0.25, length(d * vec2(1.15, 1.0)));
    color *= mix(1.0 - uVignette, 1.0, v);

    FragColor = vec4(color, 1.0);
}
