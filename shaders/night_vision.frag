#version 330 core
// Night-vision presentation. Replaces the additive green rectangle, which
// added a fixed amount of green to every pixel: the darkest shadow started at
// a mid-green and bright areas clipped, so the image lost its contrast.
//
// Here the composed frame is graded by luminance (gain -> soft shoulder ->
// shadow-lift gamma), tinted along a dark-tube to phosphor ramp, and finished
// with highlight halation, grain, vignette and optional raster lines. Level
// and tint are mirrored by Hunt/Core/NightVision.h; keep the two in step.
//
// Locals are deliberately not const: in GLSL 330 a const initializer must be a
// constant expression, and drivers disagree on accepting a uniform or texture
// in one (the strict front-end rejects it).

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uSceneTexture;
uniform vec2  uTexelSize;      // 1.0 / framebuffer size, in pixels
uniform float uRasterScale;    // 1.0 at 1080p, grows with the window height
uniform float uGain;           // scene-luminance gain (1.0 = unchanged)
uniform float uLift;           // gamma exponent, <= 1.0 brightens shadows
uniform float uBloom;          // 0..1 halation strength
uniform float uGrain;          // 0..1 sensor noise
uniform float uVignette;       // 0..1 edge darkening
uniform float uScanlines;      // 0..1 raster-row darkening
uniform float uSeed;           // advances the noise pattern a few times a second
uniform vec3  uShadowTint;
uniform vec3  uPhosphorTint;

const vec3 kLuma = vec3(0.299, 0.587, 0.114);
// Keep in step with kNightVisionShoulder in Hunt/Core/NightVision.h.
const float kShoulder = 0.72;

float Luminance(vec3 color) { return dot(color, kLuma); }

// Linear below the knee, exponential shoulder above: highlights roll toward
// 1.0 instead of clipping to it.
float Shoulder(float value) {
   if (value <= kShoulder) return value;
   const float span = 1.0 - kShoulder;
   return kShoulder + span * (1.0 - exp(-(value - kShoulder) / span));
}

float Level(float luminance) {
   return pow(clamp(Shoulder(max(luminance, 0.0) * uGain), 0.0, 1.0), uLift);
}

// Two rings of taps. Only scene luminance above the shoulder contributes, so
// the ground stays dark while the moon, sky, muzzle flash and flashlight
// halate like a real tube.
float Halation(vec2 uv) {
   const int kTaps = 6;
   float sum = 0.0;
   for (int ring = 0; ring < 2; ++ring) {
      float radius = (ring == 0 ? 3.0 : 9.0) * uRasterScale;
      for (int tap = 0; tap < kTaps; ++tap) {
         float angle = 6.2831853 * float(tap) / float(kTaps) + float(ring) * 0.5236;
         vec2 offset = vec2(cos(angle), sin(angle)) * uTexelSize * radius;
         float sampleLuma = Luminance(texture(uSceneTexture, uv + offset).rgb);
         sum += max(sampleLuma * uGain - kShoulder, 0.0);
      }
   }
   return sum / float(kTaps * 2);
}

// Deterministic screen-space hash: no noise texture, no temporal blending, so
// identical (pixel, seed) pairs always produce identical grain.
float Hash(vec2 position, float seed) {
   vec2 p = fract(position * vec2(443.8975, 397.2973) + seed);
   p += dot(p, p + 19.19);
   return fract(p.x * p.y);
}

void main() {
   vec3 scene = texture(uSceneTexture, vTexCoord).rgb;
   float level = Level(Luminance(scene));
   // Bloom can use the remaining headroom, but never hard-clips the shoulder.
   if (uBloom > 0.0) {
      level += (1.0 - level) * (1.0 - exp(-uBloom * Halation(vTexCoord)));
   }

   vec3 color = mix(uShadowTint, uPhosphorTint, level) * level;

   // Multiplicative noise keeps black truly black; additive grain would put
   // back the flat floor this pass exists to remove.
   float noise = Hash(gl_FragCoord.xy, uSeed) - 0.5;
   color *= 1.0 + noise * uGrain * 0.6;

   float raster = step(0.5, fract(gl_FragCoord.y * 0.5));
   color *= 1.0 - uScanlines * 0.18 * raster;

   float radius = length(vTexCoord * 2.0 - 1.0) * 0.7071068;
   color *= 1.0 - uVignette * smoothstep(0.45, 1.0, radius);

   FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
