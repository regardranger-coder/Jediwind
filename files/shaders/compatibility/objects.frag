#version 120
#pragma import_defines(FORCE_OPAQUE, DISTORTION)

#if @useUBO
    #extension GL_ARB_uniform_buffer_object : require
#endif

#if @useGPUShader4
    #extension GL_EXT_gpu_shader4: require
#endif

#if @diffuseMap
uniform sampler2D diffuseMap;
varying vec2 diffuseMapUV;
#endif

#if @darkMap
uniform sampler2D darkMap;
varying vec2 darkMapUV;
#endif

#if @detailMap
uniform sampler2D detailMap;
varying vec2 detailMapUV;
#endif

#if @decalMap
uniform sampler2D decalMap;
varying vec2 decalMapUV;
#endif

#if @emissiveMap
uniform sampler2D emissiveMap;
varying vec2 emissiveMapUV;
#endif

#if @normalMap
uniform sampler2D normalMap;
varying vec2 normalMapUV;
#endif

#if @envMap
uniform sampler2D envMap;
varying vec2 envMapUV;
uniform vec4 envMapColor;
#endif

#if @specularMap
uniform sampler2D specularMap;
varying vec2 specularMapUV;
#endif

#if @bumpMap
uniform sampler2D bumpMap;
varying vec2 bumpMapUV;
uniform vec2 envMapLumaBias;
uniform mat2 bumpMapMatrix;
#endif

#if @glossMap
uniform sampler2D glossMap;
varying vec2 glossMapUV;
#endif

uniform vec2 screenRes;
uniform float near;
uniform float far;
uniform float alphaRef;
uniform float distortionStrength;

#define PER_PIXEL_LIGHTING (@normalMap || @specularMap || @forcePPL)

#if !PER_PIXEL_LIGHTING
centroid varying vec3 passLighting;
centroid varying vec3 passSpecular;
centroid varying vec3 shadowDiffuseLighting;
centroid varying vec3 shadowSpecularLighting;
#else
uniform float emissiveMult;
uniform float specStrength;
#endif
varying vec3 passViewPos;
varying vec3 passNormal;
#if @normalMap || @diffuseParallax
varying vec4 passTangent;
#endif

#if @additiveBlending
#define ADDITIVE_BLENDING
#endif

#include "lib/core/fragment.h.glsl"
#include "lib/light/lighting.glsl"
#include "lib/material/parallax.glsl"
#include "lib/material/alpha.glsl"
#include "lib/util/distortion.glsl"

#include "fog.glsl"
#include "vertexcolors.glsl"
#include "shadows_fragment.glsl"
#include "compatibility/normals.glsl"

#if @softParticles
#include "lib/particle/soft.glsl"

uniform float particleSize;
uniform bool particleFade;
uniform float softFalloffDepth;
#endif

#if @particleOcclusion
#include "lib/particle/occlusion.glsl"
uniform sampler2D orthoDepthMap;
varying vec3 orthoDepthMapCoord;
#endif

#if @diffuseMap
// Jediwind: the dark side's mark on the player's body (NpcAnimation sets these
// on the player's own skin, scales and fur; 0 everywhere else). What the mark
// looks like follows the deeds that earned it (Jediwind::Effects::CorruptionLook).
uniform float jediwindCorruption; // 0 none .. 1 full
uniform vec4 jediwindCorruptionPath; // shares of blood, power and guile; w: the fiend
// x: patchy fur (Khajiit), y: this part is a face whose eyes were found, zw: what to multiply u and v by
// for the patterns to be as large on this part's mesh as on any other
uniform vec4 jediwindCorruptionStyle;
// A face's two eyes on its texture, four values each (EyeFinder in npcanimation.cpp):
//   [0] centre u, half-width in u, a texel in v, a texel in u
//   [1] the upper lid's edge and [2] the lower lid's: v = x + y t + z t^2, t = (u - centre) / half-width;
//       [1].w: +1 if the eye is at greater v than the upper lid's edge, -1 if at lesser
//   [3] the iris: centre u, v and radius in u, in v
uniform vec4 jediwindEye[8];
uniform float osg_SimulationTime;

float jediwindHash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

vec2 jediwindHash2(vec2 p)
{
    return fract(sin(vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)))) * 43758.5453);
}

float jediwindNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(jediwindHash(i), jediwindHash(i + vec2(1.0, 0.0)), f.x),
        mix(jediwindHash(i + vec2(0.0, 1.0)), jediwindHash(i + vec2(1.0, 1.0)), f.x), f.y);
}

float jediwindLuma(vec3 c)
{
    return dot(c, vec3(0.3, 0.59, 0.11));
}

// Scattered cells: x how far from the nearest border between two (0 on it), y a
// number of the cell's own, z how far from the cell's middle.
vec3 jediwindCells(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    float nearest = 8.0;
    float second = 8.0;
    float id = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
        {
            vec2 g = vec2(float(x), float(y));
            float d = length(g + jediwindHash2(i + g) - f);
            if (d < nearest)
            {
                second = nearest;
                nearest = d;
                id = jediwindHash(i + g + 17.0);
            }
            else if (d < second)
                second = d;
        }
    return vec3(second - nearest, id, nearest);
}

float jediwindSegment(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 0.0001), 0.0, 1.0);
    return length(pa - ba * h);
}

// The fiend's runes: signs of a few strokes between the points of a three by
// three lattice, some ringed, one to a square of the texture and not in every
// square. How far from the nearest stroke; `seed` the sign's own number.
float jediwindRune(vec2 uv, out float seed)
{
    vec2 g = uv * 15.0;
    vec2 cell = floor(g);
    seed = jediwindHash(cell + 41.0);
    if (seed < 0.6)
        return 9.0;
    vec2 p = (fract(g) - 0.5) * 3.1;
    float turn = seed * 40.0;
    p = mat2(cos(turn), -sin(turn), sin(turn), cos(turn)) * p;
    float d = 9.0;
    for (int i = 0; i < 9; ++i)
    {
        float n = float(i);
        if (jediwindHash(cell + n * 3.17 + 5.0) < 0.5)
            continue;
        vec2 a = (floor(jediwindHash2(cell + n * 1.31 + 2.0) * 3.0) - 1.0) * 0.72;
        vec2 b = (floor(jediwindHash2(cell + n * 2.77 + 9.0) * 3.0) - 1.0) * 0.72;
        d = min(d, jediwindSegment(p, a, b));
    }
    if (seed > 0.75)
        d = min(d, abs(length(p) - 1.08));
    return d;
}

// The mark on skin, scales and fur, and in the eyes. `glow` is light of its
// own, added after the lighting.
//   Blood: a cold pallor webbed with dark veins, bruised red sockets, red eyes.
//   Power: bone-pale skin split by deep cracks, burning yellow eyes ringed with orange.
//   Guile: a grey, shadowed face, faintly veined, with violet eyes.
//   The fiend: crimson scales, dead white eyes, glowing runes.
// Fur (a Khajiit's) goes grey in uneven patches with bare, mangy spots instead of cracking.
vec3 jediwindCorrupt(vec3 color, vec2 uv, float amount, vec4 path, vec4 style, out vec3 glow)
{
    glow = vec3(0.0);
    vec2 at = uv * style.zw; // where on the skin, for the patterns
    float luma = jediwindLuma(color);
    float blood = path.x;
    float power = path.y;
    float guile = path.z;
    float fiend = path.w;

    // The eyes: the eyeball between the lids, the iris in it, and the socket around.
    float ball = 0.0;
    float lidShade = 1.0;
    float socket = 0.0;
    vec2 iris = vec2(9.0);
    if (style.y > 0.5)
    {
        int e = abs(uv.x - jediwindEye[0].x) < abs(uv.x - jediwindEye[4].x) ? 0 : 4;
        vec4 box = jediwindEye[e];
        vec3 up = jediwindEye[e + 1].xyz;
        float way = jediwindEye[e + 1].w;
        vec3 low = jediwindEye[e + 2].xyz;
        float t = (uv.x - box.x) / box.y;
        float tc = clamp(t, -1.3, 1.3);
        float upper = up.x + (up.y + up.z * tc) * tc;
        float lower = low.x + (low.y + low.z * tc) * tc;
        float soft = 0.55 * box.z;
        ball = smoothstep(-soft, soft, (uv.y - upper) * way) * smoothstep(-soft, soft, (lower - uv.y) * way)
            * (1.0 - smoothstep(1.0, 1.0 + 1.5 * box.w / box.y, abs(t)));
        lidShade = 0.62 + 0.38 * smoothstep(0.0, 2.5 * box.z, (uv.y - upper) * way);
        iris = (uv - jediwindEye[e + 3].xy) / jediwindEye[e + 3].zw;
        vec2 middle = vec2(box.x, 0.5 * (up.x + low.x));
        vec2 size = vec2(box.y, box.y * box.z / box.w);
        socket = 1.0 - smoothstep(0.75, 2.7, length((uv - middle) / size));
    }

    // Pallor: the colour drains out of the skin.
    vec3 tint = blood * vec3(0.95, 0.89, 0.93) + power * vec3(0.97, 0.95, 0.89) + guile * vec3(0.83, 0.88, 0.98);
    vec3 pale = tint * (0.1 + 0.98 * pow(luma, 0.85));
    vec3 result;
    if (style.x > 0.5)
    {
        vec3 ash = luma * vec3(0.96, 0.97, 1.0);
        float n = 0.6 * jediwindNoise(at * 7.0) + 0.4 * jediwindNoise(at * 19.0 + 3.7);
        float grey = smoothstep(0.42, 0.58, n);
        float mange = smoothstep(0.72, 0.8, n);
        vec3 fur = mix(mix(color, ash, 0.55), ash * 1.12 + 0.05, grey);
        result = mix(color, mix(fur, luma * vec3(0.62, 0.55, 0.55), mange * 0.8), amount);
    }
    else
    {
        result = mix(color, pale, 0.86 * smoothstep(0.0, 0.7, amount));
        // Veins and cracks spread in patches, from the eyes first.
        float patches = 0.6 * jediwindNoise(at * 14.0 + 1.3) + 0.4 * jediwindNoise(at * 37.0 + 7.1);
        float cover = clamp(0.82 * amount - 0.2 + 0.5 * socket, 0.0, 1.0);
        float spread = smoothstep(1.0 - cover, 1.25 - cover, patches) * step(0.001, cover);
        vec3 fine = jediwindCells(at * 64.0 + 11.7);
        vec3 coarse = jediwindCells(at * 30.0 + 3.1);
        // Not every border splits: the lines break off and start again.
        float broken = smoothstep(0.3, 0.5, jediwindNoise(at * 47.0 + 5.3));
        float vein = (1.0 - smoothstep(0.0, 0.07, fine.x)) * spread * broken * (0.75 * blood + 0.25 * power + 0.4 * guile);
        float crack = (1.0 - smoothstep(0.008, 0.045, coarse.x)) * spread * (0.4 + 0.6 * broken)
            * (0.3 * blood + 0.9 * power + 0.12 * guile);
        float lip = smoothstep(0.045, 0.07, coarse.x) * (1.0 - smoothstep(0.07, 0.14, coarse.x)) * spread * power;
        result = mix(result, result * vec3(0.5, 0.4, 0.58), vein);
        result = result * (1.0 + 0.08 * lip);
        result = mix(result, result * vec3(0.4, 0.3, 0.3), crack);
        // The sockets darken like a bruise.
        vec3 bruise = blood * vec3(0.62, 0.24, 0.26) + power * vec3(0.52, 0.3, 0.24) + guile * vec3(0.38, 0.32, 0.52);
        result *= mix(vec3(1.0), bruise, socket * (0.25 + 0.75 * socket) * smoothstep(0.05, 0.75, amount));
    }

    // The fiend: crimson scales, each a little dome between dark grooves, and runes burning in them.
    if (fiend > 0.0)
    {
        vec3 scale = jediwindCells(at * 64.0);
        float groove = 1.0 - smoothstep(0.02, 0.13, scale.x);
        float dome = 1.0 - smoothstep(0.0, 0.62, scale.z);
        vec3 crimson = mix(vec3(0.3, 0.0, 0.015), vec3(1.0, 0.13, 0.07), clamp(1.35 * luma, 0.0, 1.0));
        crimson *= (0.7 + 0.25 * scale.y) * (0.72 + 0.5 * dome);
        crimson = mix(crimson, crimson * 0.22, groove);
        crimson *= 1.0 - 0.8 * socket * socket;
        float seed;
        float d = jediwindRune(at, seed);
        float stroke = (1.0 - smoothstep(0.04, 0.1, d)) * (1.0 - socket);
        float halo = exp(-8.0 * d) * (1.0 - socket);
        float pulse = 0.72 + 0.28 * sin(1.7 * osg_SimulationTime + 6.2832 * seed);
        crimson = mix(crimson, vec3(0.04, 0.0, 0.0), 0.6 * stroke);
        glow += (vec3(1.0, 0.7, 0.28) * 0.85 * stroke + vec3(0.9, 0.3, 0.04) * 0.3 * halo) * pulse * fiend * amount;
        result = mix(result, crimson, fiend * amount);
    }

    if (ball > 0.0)
    {
        float r = length(iris);
        float disc = 1.0 - smoothstep(0.86, 1.06, r);
        float pupil = 1.0 - smoothstep(0.26, 0.4, r);
        vec3 inner = blood * vec3(1.0, 0.45, 0.2) + power * vec3(1.0, 0.86, 0.22) + guile * vec3(0.8, 0.62, 1.0);
        vec3 rim = blood * vec3(0.9, 0.06, 0.03) + power * vec3(0.95, 0.36, 0.04) + guile * vec3(0.38, 0.14, 0.8);
        vec3 fire = mix(inner, rim, smoothstep(0.35, 0.95, r));
        fire *= 1.0 - 0.55 * smoothstep(0.84, 1.0, r);
        fire = mix(fire, vec3(0.03, 0.01, 0.01), 0.93 * pupil);
        vec3 whiteTint = blood * vec3(0.95, 0.62, 0.6) + power * vec3(0.95, 0.88, 0.7) + guile * vec3(0.8, 0.8, 0.94);
        vec3 white = whiteTint * (0.5 + 0.3 * luma);
        vec3 eye = mix(white, fire, disc) * lidShade;
        vec3 eyeGlow = fire * disc * 0.55 * smoothstep(0.35, 1.0, amount);
        // The fiend's are dead: white all over, the iris a ghost of itself.
        vec3 dead = vec3(0.8, 0.84, 0.9) * (0.6 + 0.4 * lidShade) * (1.0 - 0.18 * disc * smoothstep(0.6, 1.0, r));
        eye = mix(eye, dead, fiend);
        eyeGlow = mix(eyeGlow, vec3(0.3, 0.33, 0.4) * lidShade, fiend);
        float turned = ball * smoothstep(0.1, 0.55, amount);
        result = mix(result, eye, turned);
        glow = mix(glow, eyeGlow, turned);
    }
    return result;
}
#endif

void main()
{
#if @particleOcclusion
    applyOcclusionDiscard(orthoDepthMapCoord, texture2D(orthoDepthMap, orthoDepthMapCoord.xy * 0.5 + 0.5).r);
#endif

    // only offset diffuse and normal maps for now, other textures are more likely to be using a completely different UV set
    vec2 offset = vec2(0.0);

#if @parallax || @diffuseParallax
#if @parallax
    float height = texture2D(normalMap, normalMapUV).a;
#else
    float height = texture2D(diffuseMap, diffuseMapUV).a;
#endif
    offset = getParallaxOffset(transpose(normalToViewMatrix) * normalize(-passViewPos), height);
#endif

vec2 screenCoords = gl_FragCoord.xy / screenRes;

#if @diffuseMap
    gl_FragData[0] = texture2D(diffuseMap, diffuseMapUV + offset);

#if defined(DISTORTION) && DISTORTION
    gl_FragData[0].a *= getDiffuseColor().a;
    gl_FragData[0] = applyDistortion(gl_FragData[0], distortionStrength, gl_FragCoord.z, sampleOpaqueDepthTex(screenCoords / @distorionRTRatio).x);
    return;
#endif

#if @diffuseParallax
    gl_FragData[0].a = 1.0;
#else
    gl_FragData[0].a *= coveragePreservingAlphaScale(diffuseMap, diffuseMapUV + offset);
#endif
#else
    gl_FragData[0] = vec4(1.0);
#endif

    vec4 diffuseColor = getDiffuseColor();
    gl_FragData[0].a *= diffuseColor.a;

#if @darkMap
    gl_FragData[0] *= texture2D(darkMap, darkMapUV);
    gl_FragData[0].a *= coveragePreservingAlphaScale(darkMap, darkMapUV);
#endif

    gl_FragData[0].a = alphaTest(gl_FragData[0].a, alphaRef);

#if @diffuseMap
    vec3 jediwindGlow = vec3(0.0);
    if (jediwindCorruption > 0.0)
        gl_FragData[0].xyz = jediwindCorrupt(gl_FragData[0].xyz, diffuseMapUV, jediwindCorruption,
            jediwindCorruptionPath, jediwindCorruptionStyle, jediwindGlow);
#endif

#if @normalMap
    vec4 normalTex = texture2D(normalMap, normalMapUV + offset);
    vec3 normal = normalTex.xyz * 2.0 - 1.0;
#if @reconstructNormalZ
    normal.z = sqrt(1.0 - dot(normal.xy, normal.xy));
#endif
    vec3 viewNormal = normalToView(normal);
#else
    vec3 viewNormal = normalize(gl_NormalMatrix * passNormal);
#endif

    vec3 viewVec = normalize(passViewPos);

#if @detailMap
    gl_FragData[0].xyz *= texture2D(detailMap, detailMapUV).xyz * 2.0;
#endif

#if @decalMap
    vec4 decalTex = texture2D(decalMap, decalMapUV);
    gl_FragData[0].xyz = mix(gl_FragData[0].xyz, decalTex.xyz, decalTex.a * diffuseColor.a);
#endif

#if @envMap

    vec2 envTexCoordGen = envMapUV;
    float envLuma = 1.0;

#if @normalMap
    // if using normal map + env map, take advantage of per-pixel normals for envTexCoordGen
    vec3 r = reflect( viewVec, viewNormal );
    float m = 2.0 * sqrt( r.x*r.x + r.y*r.y + (r.z+1.0)*(r.z+1.0) );
    envTexCoordGen = vec2(r.x/m + 0.5, r.y/m + 0.5);
#endif

#if @bumpMap
    vec4 bumpTex = texture2D(bumpMap, bumpMapUV);
    envTexCoordGen += bumpTex.rg * bumpMapMatrix;
    envLuma = clamp(bumpTex.b * envMapLumaBias.x + envMapLumaBias.y, 0.0, 1.0);
#endif

    vec3 envEffect = texture2D(envMap, envTexCoordGen).xyz * envMapColor.xyz * envLuma;

#if @glossMap
    envEffect *= texture2D(glossMap, glossMapUV).xyz;
#endif

#if @preLightEnv
    gl_FragData[0].xyz += envEffect;
#endif

#endif

    float shadowing = unshadowedLightRatio(-passViewPos.z);
    vec3 lighting, specular;
#if !PER_PIXEL_LIGHTING
    lighting = passLighting + shadowDiffuseLighting * shadowing;
    specular = passSpecular + shadowSpecularLighting * shadowing;
#else
#if @specularMap
    vec4 specTex = texture2D(specularMap, specularMapUV);
    float shininess = specTex.a * 255.0;
    vec3 specularColor = specTex.xyz;
#else
    float shininess = gl_FrontMaterial.shininess;
    vec3 specularColor = getSpecularColor().xyz;
#endif
    vec3 diffuseLight, ambientLight, specularLight;
    doLighting(passViewPos, viewNormal, shininess, shadowing, diffuseLight, ambientLight, specularLight);
    lighting = diffuseColor.xyz * diffuseLight + getAmbientColor().xyz * ambientLight + getEmissionColor().xyz * emissiveMult;
    specular = specularColor * specularLight * specStrength;
#endif

    clampLightingResult(lighting);
    gl_FragData[0].xyz = gl_FragData[0].xyz * lighting + specular;

#if @diffuseMap
    // Corrupted eyes and the fiend's runes glow, even in the dark.
    gl_FragData[0].xyz += jediwindGlow;
#endif

#if @envMap && !@preLightEnv
    gl_FragData[0].xyz += envEffect;
#endif

#if @emissiveMap
    gl_FragData[0].xyz += texture2D(emissiveMap, emissiveMapUV).xyz;
#endif

    gl_FragData[0] = applyFogAtPos(gl_FragData[0], passViewPos, far);

#if !defined(FORCE_OPAQUE) && @softParticles
    gl_FragData[0].a *= calcSoftParticleFade(
        viewVec,
        passViewPos,
        viewNormal,
        near,
        far,
        sampleOpaqueDepthTex(screenCoords).x,
        particleSize,
        particleFade,
        softFalloffDepth
    );
#endif

#if defined(FORCE_OPAQUE) && FORCE_OPAQUE
    // having testing & blending isn't enough - we need to write an opaque pixel to be opaque
    gl_FragData[0].a = 1.0;
#endif

#if !defined(FORCE_OPAQUE) && !@disableNormals
    gl_FragData[1].xyz = viewNormal * 0.5 + 0.5;
#endif

    applyShadowDebugOverlay();
}
