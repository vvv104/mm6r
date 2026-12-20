$input v_ndc

// Background of outdoor maps (render/outdoor_background.h). Above the
// horizon our own sky (05-rendering.md): the air coloured by the sun's
// height (blue by day, red at sunset towards the sun, dark at night), the
// sun's disc and its glow, the moon lit by the sun as its phase has it,
// the stars at night, and the clouds on an endless plane above the camera,
// worked out from noise: as many as the weather's cover, as large as its
// cloud size, drifting with the wind, lit from the side of the sun or the
// moon, hiding what lies behind them. Below it an endless sea, its water
// texture darkened by the hour, under waves that mirror the sky (water.sh); beyond the square the party walks it fades
// into the fog, and the sky at the horizon (assets/outdoor_lighting.h). In
// the map's own fog the sky is all its colour and the sea fades into it by
// its distance (rules/weather.h; found in the exe: 0x47a2d9).

#include <bgfx_shader.sh>

#include "clouds.sh"
#include "sky.sh"
#include "water.sh"

SAMPLER2D(s_water, 0);
uniform mat4 u_inverseViewProjection;
uniform vec4 u_seaPlane;    // x: sea level, y: units per texture, zw: flow in textures
uniform vec4 u_fog;         // rgb: the fog, w: 1 to draw it
uniform vec4 u_fogEdge;     // x: the edge, y: the depth (assets::fogShare), z: the sky's band
uniform vec4 u_mist;        // rgb: the map's fog, w: its share beyond its end (0: none)
uniform vec4 u_mistRange;   // x: where it begins, y: where it is whole

void main()
{
	vec4 far = mul(u_inverseViewProjection, vec4(v_ndc, 1.0, 1.0));
	vec3 ray = normalize(far.xyz / far.w - u_eye.xyz);
	vec3 color;
	if (ray.z > 0.0)
	{
		color = skyColour(ray, u_eye.xy);
		// The sky at the horizon, a band of u_fogEdge.z (the sine of its height).
		float t = clamp(1.0 - ray.z / u_fogEdge.z, 0.0, 1.0);
		color = mix(color, u_fog.rgb * u_eye.w, t * t * (3.0 - 2.0 * t) * u_fog.w);
		if (u_mist.w > 0.0)
		{
			color = u_mist.rgb * u_eye.w;
		}
	}
	else
	{
		float drop = max(u_eye.z - u_seaPlane.x, 1.0);
		vec2 hit = u_eye.xy + ray.xy * (drop / max(-ray.z, 0.00001));
		// The water's own colour under the waves, not its texture's pattern.
		color = u_waterColour.rgb * u_eye.w;
		// The waves and the sky in them.
		vec3 surface = vec3(hit, u_seaPlane.x);
		float far = distance(surface, u_eye.xyz);
		vec4 haze = vec4(u_mist.rgb * u_eye.w, u_mist.w > 0.0 ? 1.0 : 0.0);
		// A pixel's sides there from its distance and how low the eye looks
		// (no derivatives in this branch): across the view as far as a
		// pixel's angle, along it longer the lower the eye looks.
		const float pixel = 0.0015; // radians
		vec2 ahead = length(ray.xy) > 0.0001 ? normalize(ray.xy) : vec2(1.0, 0.0);
		vec2 alongView = ahead * (far * pixel / max(-ray.z, 0.02));
		vec2 acrossView = vec2(-ahead.y, ahead.x) * (far * pixel);
		vec4 waves = seaWaves(hit, alongView, acrossView, vec2(1.0, 0.0), 0.0);
		vec3 normal = wavesNormal(waves);
		color = waterSurface(color, surface, (u_eye.xyz - surface) / max(far, 1.0), normal, haze,
		                     vec4_splat(0.0));
		// The sun mirrored by its ripples, as far as the clouds let it through.
		vec3 sun = normalize(u_sun.xyz);
		vec2 under = hit + sun.xy * (u_skyPlane.x / max(sun.z, 0.05));
		float light = (1.0 - 0.92 * cloudDensity(under)) * (1.0 - 0.7 * clamp(u_mist.w, 0.0, 1.0));
		color += sunOnWater((u_eye.xyz - surface) / max(far, 1.0), waves, light) * u_eye.w;
		float t = clamp((max(abs(hit.x), abs(hit.y)) - u_fogEdge.x) / u_fogEdge.y, 0.0, 1.0);
		color = mix(color, u_fog.rgb * u_eye.w, t * t * (3.0 - 2.0 * t) * u_fog.w);
		if (u_mist.w > 0.0)
		{
			float m = clamp((far - u_mistRange.x) / max(u_mistRange.y - u_mistRange.x, 1.0), 0.0, 1.0);
			color = mix(color, u_mist.rgb * u_eye.w, m * u_mist.w);
		}
	}
	// A little noise of under a step of the screen's colours, so that the
	// slow gradients round the sun show no rings.
	float dither = hash3(vec3(gl_FragCoord.xy, 3.1)) - 0.5;
	gl_FragColor = vec4(color + vec3_splat(dither / 255.0), 1.0);
}
