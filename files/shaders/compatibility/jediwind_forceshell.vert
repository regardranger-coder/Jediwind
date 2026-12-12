#version 120

// Jediwind: a Force shell (Jediwind::Effects::ForceShell), the body drawn again a
// little off its surface.

#include "lib/core/vertex.h.glsl"

uniform float shellBulge;

varying vec3 shellViewPos;
varying vec3 shellNormal;
varying vec2 shellUV;
varying float shellNear;

void main(void)
{
    vec4 viewPos = modelToView(gl_Vertex);
    shellNormal = normalize(gl_NormalMatrix * gl_Normal);
    // Right before the eye (one's own hands in first person) the shell keeps close and dim:
    // at full size it would be slabs across the view.
    shellNear = clamp(length(viewPos.xyz) / 120.0, 0.08, 1.0);
    viewPos.xyz += shellNormal * shellBulge * shellNear;
    shellViewPos = viewPos.xyz;
    shellUV = gl_MultiTexCoord0.xy;
    gl_ClipVertex = viewPos;
    gl_Position = viewToClip(viewPos);
}
