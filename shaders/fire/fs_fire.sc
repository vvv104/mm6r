$input v_world

// A torch's fire (render::FireEffects, 05-rendering.md): a rag wrapped round
// the top of the shaft, charred, its embers glowing, and the flame hugging it
// and rising from it, its tongues from noise drifting up. All of it is worked
// out along the ray from the eye through this pixel, in the pixels of the
// torch's picture (u_fireBase.w map units each) about the middle of the
// shaft's top (u_fireBase.xyz), z up: the flame's light added up as the ray
// goes through it, a little of what is behind taken by it, the rag opaque.
// Out: the light (premultiplied) and how much it covers.

#include <bgfx_shader.sh>

uniform vec4 u_fireBase;  // xyz: the middle of the shaft's top, w: map units a pixel of the picture
uniform vec4 u_fireShape; // x: the rag's radius, y: its height, z: the flame's height, w: its radius (pixels)
uniform vec4 u_fireEye;   // xyz: the eye, w: seconds (this fire's own)
uniform vec4 u_fireMouth; // x: the flame's radius where it leaves the top, y: its body's;
                          // z: how deep a pile burning under the top goes, w: its radius there (pixels)

#define FIRE_STEPS 32

#include "fire.sh"

void main()
{
	float pixel = u_fireBase.w;
	float ragRadius = u_fireShape.x;
	float ragHeight = u_fireShape.y;
	float flameHeight = u_fireShape.z;
	float flameRadius = u_fireShape.w;
	float time = u_fireEye.w;
	vec3 origin = (u_fireEye.xyz - u_fireBase.xyz) / pixel;
	vec3 dir = normalize(v_world - u_fireEye.xyz);

	// Where the ray is within the fire's cylinder (the tongues sway out of
	// the flame's radius by a few pixels).
	float pileDepth = u_fireMouth.z;
	float pileRadius = u_fireMouth.w;
	bool pile = pileDepth > 0.0;
	float reach = max(flameRadius, pileRadius) + 4.0;
	float low = -max(ragHeight, pileDepth) - 1.0;
	float high = flameHeight + 4.0;
	float enter = 0.0;
	float leave = 1.0e6;
	float a = dot(dir.xy, dir.xy);
	if (a > 1.0e-6)
	{
		float b = dot(origin.xy, dir.xy);
		float c = dot(origin.xy, origin.xy) - reach * reach;
		float disc = b * b - a * c;
		if (disc <= 0.0)
		{
			discard;
		}
		float root = sqrt(disc);
		enter = (-b - root) / a;
		leave = (-b + root) / a;
	}
	if (abs(dir.z) > 1.0e-6)
	{
		float z0 = (low - origin.z) / dir.z;
		float z1 = (high - origin.z) / dir.z;
		enter = max(enter, min(z0, z1));
		leave = min(leave, max(z0, z1));
	}
	enter = max(enter, 0.0);
	if (leave <= enter)
	{
		discard;
	}

	float stride = (leave - enter) / float(FIRE_STEPS);
	vec3 light = vec3(0.0, 0.0, 0.0);
	float through = 1.0;
	for (int i = 0; i < FIRE_STEPS; ++i)
	{
		vec3 q = origin + dir * (enter + (float(i) + 0.5) * stride);
		float r = length(q.xy);
		float h = q.z;
		// The rag: thicker in its middle, as wound, rounded off at its top.
		float down = clamp(-h / ragHeight, 0.0, 1.0);
		float ragAt = ragRadius * (0.86 + 0.14 * sin(down * 3.14159265)) - clamp(h + 1.5, 0.0, 9.0) * 0.8;
		if (h < 0.0 && h > -ragHeight && r < ragAt)
		{
			float ember = fireFbm4(q * vec3(0.35, 0.35, 0.5) + vec3(0.0, 0.0, -time * 0.3));
			float glow = clamp((ember - 0.56) * 5.0, 0.0, 1.0) * clamp(1.0 + h / ragHeight * 0.6, 0.2, 1.0);
			vec3 charred = vec3(0.07, 0.045, 0.03) * (0.6 + 0.8 * fireFbm2(q * 0.9));
			vec3 rag = charred + glow * vec3(1.0, 0.35, 0.05) * 1.4;
			gl_FragColor = vec4(light + rag * through, 1.0);
			return;
		}
		// The flame: round the rag thin; over the top leaving its mouth (the
		// rag's top, a cup's opening), widening to its body soon above it and
		// narrowing as it rises, swayed and torn into tongues by noise
		// drifting up. A pile (a campfire's logs) burns all over in one
		// body: from its bottom, as wide as the pile, narrowing up to the
		// tip, thin low down for the logs to show through; swaying more and
		// torn wider than a torch's.
		float span = pileDepth + flameHeight;
		float rise = pile ? clamp((h + pileDepth) / span, 0.0, 1.0) : clamp(h / flameHeight, 0.0, 1.0);
		float wild = pile ? 2.2 : 1.0;
		// Farther out than the flame can reach here, swayed and torn the
		// most (both noises below lie in 0..0.75), or below where it starts:
		// none, its noise not worked out.
		float widestAt = pile ? pileRadius * pow(1.0 - rise, 0.6) : max(ragRadius + 1.0, max(u_fireMouth.x, u_fireMouth.y) * pow(1.0 - rise, 0.8));
		float farthest = widestAt + 0.5 + 0.375 * (2.0 + 5.0 * rise) * wild + 0.5 * 11.41 * rise * wild + 2.0;
		if (r > farthest || h < (pile ? -pileDepth : -ragHeight * 0.8))
		{
			continue;
		}
		float sway = fireFbm2(q * vec3(0.12, 0.12, 0.09) + vec3(0.0, 0.0, -time * 1.6)) - 0.5;
		float swayed = length(q.xy + sway * vec2(9.0, 7.0) * rise * wild);
		float widest = mix(u_fireMouth.x, u_fireMouth.y, smoothstep(0.0, flameHeight * 0.15, h));
		float radius = h < 0.0 ? ragRadius + 1.0 : widest * pow(1.0 - rise, 0.8) + 0.5;
		radius = pile ? pileRadius * pow(1.0 - rise, 0.6) + 0.5 : radius;
		// Its edge torn by finer noise running up faster, the more the higher.
		float torn = fireFbm2(q * vec3(0.45, 0.45, 0.3) + vec3(0.0, 0.0, -time * 3.4)) - 0.375;
		radius += torn * (2.0 + 5.0 * rise) * wild;
		radius = h < (pile ? -pileDepth : -ragHeight * 0.8) ? 0.0 : radius;
		float body = clamp((radius - swayed) / 2.0, 0.0, 1.0);
		if (body > 0.0)
		{
			float density;
			if (!pile)
			{
				float tongues = fireFbm4(q * vec3(0.22, 0.22, 0.16) + vec3(0.0, 0.0, -time * 2.4));
				density = body * clamp(tongues * 1.9 - 0.2 - rise * 0.75, 0.0, 1.0) * 1.3;
			}
			else
			{
				// Separate tongues: noise drawn out upward, cut sharp, empty
				// between them, the logs showing there; fewer low down and
				// near the tip.
				float strands = fireFbm4(q * vec3(0.17, 0.17, 0.055) + vec3(0.0, 0.0, -time * 2.2));
				float cut = 0.5 + 0.08 * (1.0 - smoothstep(0.0, 0.3, rise)) + 0.12 * rise;
				density = body * smoothstep(cut, cut + 0.07, strands) * 0.8;
			}
			// By the rag's sides thin, growing smoothly into the body over a
			// few pixels about the rag's top, so that no seam shows there; a
			// pile's thin at its bottom, growing up to half its height.
			float sides = 0.3 * clamp(1.0 + h / max(ragHeight, 1.0), 0.0, 1.0);
			float grown = smoothstep(-0.15, 0.35, h / max(ragHeight, 4.0));
			sides = pile ? 0.18 : sides;
			grown = pile ? smoothstep(0.05, 0.5, rise) : grown;
			density *= mix(sides, 1.0, grown);
			float core = 0.22 * (1.0 - rise) * (1.0 - rise) * mix(0.3, 1.0, grown);
			float heat = clamp(density * 0.95 * (1.0 - rise * 0.6) + core, 0.0, 1.0);
			// Through a pile the ray goes a long way: each step gives less.
			float thin = pile ? 0.45 : 1.0;
			light += fireColour(heat) * density * 0.9 * thin * through * stride;
			through *= exp(-density * stride * 0.22 * thin);
			if (through < 0.02)
			{
				break; // nothing behind shows any more
			}
		}
	}
	gl_FragColor = vec4(light, 1.0 - through);
}
