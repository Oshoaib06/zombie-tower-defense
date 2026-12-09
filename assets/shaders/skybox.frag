#version 330 core

in vec3 vDir;

uniform samplerCube uSky;
uniform vec3 uTint;           // time-of-day color multiplier
uniform vec3 uToSun;          // unit vector toward the sun
uniform float uSunVisibility; // 0 at night
uniform vec3 uToMoon;         // unit vector toward the moon
uniform float uNight;         // 0 = day, 1 = full night

out vec4 FragColor;

float hash(vec3 p) {
    return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
}

void main() {
    vec3 dir = normalize(vDir);
    vec3 color = texture(uSky, dir).rgb * uTint;

    // Sun disc + glow. Values above 1.0 make it bloom when post-processing is on.
    float cosA = max(dot(dir, uToSun), 0.0);
    float disc = smoothstep(0.9993, 0.9996, cosA);
    float glow = pow(cosA, 64.0) * 0.5;
    color += vec3(1.0, 0.9, 0.7) * (disc * 6.0 + glow) * uSunVisibility;

    if (uNight > 0.0) {
        // Stars: hash the direction on a fine 3D grid; a few cells light up.
        // Fade them in toward the zenith and let them twinkle slightly per cell.
        vec3 cell = floor(dir * 350.0);
        float h = hash(cell);
        float star = step(0.9965, h) * smoothstep(0.05, 0.35, dir.y);
        color += vec3(0.9, 0.95, 1.0) * star * (0.6 + 1.4 * fract(h * 97.0)) * uNight;

        // Moon: soft disc with a faint halo.
        float cosM = max(dot(dir, uToMoon), 0.0);
        float moon = smoothstep(0.9990, 0.9994, cosM);
        color += vec3(0.85, 0.9, 1.0) * (moon * 2.5 + pow(cosM, 200.0) * 0.25) * uNight;
    }

    FragColor = vec4(color, 1.0);
}
