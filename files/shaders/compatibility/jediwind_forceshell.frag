#version 120

// Jediwind: a Force shell. Its image is seen as a reflection that turns and ripples
// over the body; the rim is brighter, as through the edge of a film of light.

uniform sampler2D diffuseMap;
uniform sampler2D shellMap;
uniform vec3 shellColour; // the shell's colour times its fade
uniform float shellTime;
uniform bool shellSight;

varying vec3 shellViewPos;
varying vec3 shellNormal;
varying vec2 shellUV;
varying float shellNear;

void main()
{
    // Not over the holes of hair and torn cloth.
    if (texture2D(diffuseMap, shellUV).a < 0.4)
        discard;

    vec3 view = normalize(shellViewPos);
    vec3 normal = normalize(shellNormal);
    vec2 uv = reflect(view, normal).xy * 0.5;
    float image;
    if (shellSight)
    {
        float drift = shellTime * 0.1;
        image = texture2D(shellMap, uv * 0.7 + vec2(drift, -drift)).g + texture2D(shellMap, uv * 0.7 + drift).g;
    }
    else
    {
        float turn = shellTime * 1.75;
        uv = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * uv;
        uv += 0.15 * sin((uv.yx + shellTime * 0.6) * 6.2832);
        image = texture2D(shellMap, uv * 0.6).g;
    }
    float rim = 1.0 - abs(dot(normal, view));
    float light = (0.16 + 0.34 * image + 0.6 * rim * rim) * mix(0.3, 1.0, shellNear);

    // Gone in the fog, as the body is.
    float fog = clamp((length(shellViewPos) - gl_Fog.start) * gl_Fog.scale, 0.0, 1.0);
    gl_FragData[0] = vec4(shellColour * light * (1.0 - fog), 1.0);
}
