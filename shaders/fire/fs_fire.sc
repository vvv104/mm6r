$input v_world

// A torch's fire (render::FireEffects, 05-rendering.md): a rag wrapped round
// the top of the shaft, charred, its embers glowing, and the flame hugging it
// and rising from it, its tongues from noise drifting up. All of it is worked
// out along the ray from the eye through this pixel, in the pixels of the
// torch's picture (u_fireBase.w map units each) about the middle of the
// shaft's top (u_fireBase.xyz), z up: the flame's light added up as the ray
// goes through it, a little of what is behind taken by it, the rag opaque.
// Out: the light (premultiplied) and how much it covers, and as its depth
// that of the first point where the ray meets the fire, not the quad's (it
// stands before the fire, toward the eye): a wall between, a torch on its
// far side, hides it.

#include <bgfx_shader.sh>

uniform vec4 u_fireBase;  // xyz: the middle of the shaft's top, w: map units a pixel of the picture
uniform vec4 u_fireShape; // x: the rag's radius, y: its height, z: the flame's height, w: its radius (pixels)
uniform vec4 u_fireEye;   // xyz: the eye, w: seconds (this fire's own)
uniform vec4 u_fireMouth; // x: the flame's radius where it leaves the top, y: its body's;
                          // z: how deep a pile burning under the top goes, w: its radius there (pixels)
uniform vec4 u_fireForm;  // x: 1 for a free flame (no outline of a cone: see the free flame in main), 0 for a cone;
                          // y: a free flame's: how deep under its seat its roots go (pixels: as far as it
                          // was lifted); a cone's: how high its base arches over a cup in the middle;
                          // zw: the pictures' right, level (the sprites are turned to the eye about z)
uniform vec4 u_fireSheet; // xy: a flame in its original's shape (render::FireShape): the mask's width and
                          // height (0: no shape); z: the pictures' row at the base, w: their column under it
uniform vec4 u_fireFloor[3]; // how low it may go (render::Fire::floor): steps (column, row) two to a vector,
                             // from each column on down to its row (a column of 1e6: none)
SAMPLER2D(s_fireMask, 0);

#define FIRE_STEPS 32
// How high above its height a free flame's highest tongue may fly.
#define FREE_TALLEST 1.35

#include "fire.sh"

// The original's flame at a pixel of its pictures: r how bright, a how
// often it is there; nothing off the picture.
vec4 fireMask(float column, float row)
{
	float width = u_fireSheet.x;
	float height = u_fireSheet.y;
	if (column < 0.0 || column >= width || row < 0.0 || row >= height)
	{
		return vec4(0.0, 0.0, 0.0, 0.0);
	}
	vec2 uv = vec2((floor(column) + 0.5) / width, (floor(row) + 0.5) / height);
	return texture2DLod(s_fireMask, uv, 0.0);
}

// The depth of the point `t` pixels along the ray from the eye.
float fireDepth(vec3 dir, float t)
{
	vec4 clip = mul(u_viewProj, vec4(u_fireEye.xyz + dir * (t * u_fireBase.w), 1.0));
	float depth = clip.z / clip.w;
#if BGFX_SHADER_LANGUAGE_GLSL
	depth = depth * 0.5 + 0.5;
#endif
	return clamp(depth, 0.0, 1.0);
}

// The lowest row of the pictures a flame may reach at a column of them;
// left of its first step, none.
float fireFloor(float column)
{
	float lowest = 1.0e6;
	for (int i = 0; i < 3; ++i)
	{
		vec4 steps = u_fireFloor[i];
		lowest = column >= steps.x ? steps.y : lowest;
		lowest = column >= steps.z ? steps.w : lowest;
	}
	return lowest;
}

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
	// A free flame leans and throws off tongues farther and higher.
	bool freeFlame = u_fireForm.x > 0.5;
	float reach = max(max(flameRadius, pileRadius), u_fireMouth.x) + (freeFlame ? 20.0 : 4.0);
	float roots = freeFlame ? u_fireForm.y : 0.0;
	float low = -max(max(ragHeight, pileDepth), roots) - (freeFlame ? 8.0 : 1.0);
	float dome = freeFlame ? 0.0 : u_fireForm.y;
	float high = flameHeight * (freeFlame ? FREE_TALLEST : 1.0) + dome + 4.0;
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
	// Each pixel's steps shifted by its own share of a step (interleaved
	// gradient noise), so that a solid flame shows no rings of the steps.
	float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	// Where the ray first met the fire: the step before the one that first
	// took some of what is behind.
	float first = -1.0;
	float at = enter;
	for (int i = 0; i < FIRE_STEPS; ++i)
	{
		if (first < 0.0 && through < 0.995)
		{
			first = at;
		}
		at = enter + (float(i) + jitter) * stride;
		vec3 q = origin + dir * at;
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
			gl_FragDepth = fireDepth(dir, first < 0.0 ? at : first);
			return;
		}
		// A flame in its original's shape (the user's design): the
		// original's flame as it stands on the whole (how often each pixel
		// burns over its frames), thick about the pictures' plane, swayed by
		// noise rising fast, the more the higher, and cut by it into tongues
		// that tear off and fade going up, burning freely, not frame by
		// frame; its heat the original's brightness there.
		if (u_fireSheet.x > 0.5)
		{
			vec2 aside = u_fireForm.zw;
			float u = dot(q.xy, aside);
			float d = dot(q.xy, vec2(-aside.y, aside.x));
			float row = u_fireSheet.z - h;
			float up = clamp(h / max(flameHeight, 1.0), 0.0, 1.0);
			// Narrower about its middle height than the original's shape
			// (the user's wish): the shape read that much wider out there.
			float waist = 1.0 + 0.3 * exp(-pow((up - 0.5) / 0.22, 2.0));
			float column = u_fireSheet.w + u * waist;
			vec2 sway = vec2(fireFbm2(vec3(q.xy * 0.15, h * 0.1 - time * 3.0)),
				fireFbm2(vec3(q.xy * 0.15 + 7.0, h * 0.1 - time * 3.3))) - 0.375;
			sway *= 2.0 + 6.0 * up;
			vec4 body = fireMask(column + sway.x, row + sway.y);
			float flick = fireFbm4(q * vec3(0.25, 0.25, 0.18) + vec3(0.0, 0.0, -time * 4.0)) / 0.9375;
			float thick = max(3.0, u_fireMouth.x * 0.45);
			float depth = exp(-d * d / (thick * thick));
			// Tongues: noise drawn out upward and rising fast, cut by a bar
			// growing with the height and where the original burns seldom,
			// so that the body breaks up into tongues that tear off.
			float flow = fireFbm4(vec3(u * 0.16, d * 0.16, h * 0.08 - time * 4.5)) / 0.9375;
			float bar = mix(0.18, 0.62, up) + 0.25 * (1.0 - body.a);
			float tongue = smoothstep(bar, bar + 0.12, flow);
			float density = depth * smoothstep(0.0, 0.35, body.a) * tongue * 2.0;
			if (density <= 0.001)
			{
				continue;
			}
			// Strands running up fast, drawn out upward: bright tongues and
			// dark red between them, in its colour only, so that it still
			// covers all it must; fewer low down, where it burns whole.
			float strands = fireFbm4(vec3(u * 0.3, d * 0.3, h * 0.07 - time * 5.0)) / 0.9375;
			float streak = mix(0.45, 1.15, smoothstep(0.3, 0.75, strands));
			streak = mix(1.0, streak, smoothstep(0.05, 0.4, up));
			float heat = clamp(body.r * streak * (0.85 + 0.3 * flick), 0.0, 1.0);
			// Light given and taken by the same share, so that a thick
			// flame shows its colour, never brighter.
			float taken = 1.0 - exp(-density * stride * 0.22);
			light += fireColour(heat) * taken * through;
			through *= 1.0 - taken;
			if (through < 0.02)
			{
				break;
			}
			continue;
		}
		// A free flame (the burning rock's, the user's design): no outline
		// of a cone. Its whole height flickers, now tall, now short, as the
		// original's pictures; noise flowing up, bent aside the more the
		// higher, is cut by a bar rising with the height, so that the body
		// breaks up into tongues and lumps tearing off and flying up; its
		// width wanders with height and time, falling off softly from the
		// middle; it rises from roots of their own heights, not a flat
		// bottom, down into the vent it was lifted from (closing the hole the
		// original's flame leaves in the picture), as wide as its mouth
		// there; its lumps going up darken at
		// their edges into soot.
		if (freeFlame)
		{
			float tall = flameHeight * mix(0.6, 1.05, clamp(fireFbm2(vec3(3.1, 7.7, time * 0.7)) / 0.75, 0.0, 1.0));
			float up = h / tall;
			if (up > FREE_TALLEST / 1.05 || r > reach)
			{
				continue;
			}
			float bend = 4.0 + 14.0 * clamp(up, 0.0, 1.0);
			vec2 aside = vec2(fireFbm2(q * vec3(0.05, 0.05, 0.04) + vec3(0.0, 0.0, -time * 1.2)),
				fireFbm2(q * vec3(0.05, 0.05, 0.04) + vec3(13.0, 5.0, -time * 1.3))) - 0.375;
			vec2 across = q.xy + aside * bend;
			float wide = mix(u_fireMouth.x, u_fireMouth.y, smoothstep(0.0, flameHeight * 0.2, h));
			wide *= 0.7 + 0.6 * fireFbm2(vec3(h * 0.05, 1.7, time * 0.6)) / 0.75;
			// Low down one solid body with a clear edge (the user's wish:
			// one piece, not blurred at the bottom), covering where the
			// original's flame was cut; higher, falling off softly.
			float spread = dot(across, across) / (wide * wide);
			float bottom = 1.0 - smoothstep(0.1, 0.4, up);
			float falloff = exp(-1.6 * mix(spread, spread * spread * 2.0, bottom));
			float root = (fireFbm2(vec3(q.xy * 0.12, time * 0.6)) - 0.375) * 8.0 - roots;
			float rooted = smoothstep(root - 0.5, root + 1.0, h);
			float flow = fireFbm4(vec3(across, h) * vec3(0.13, 0.13, 0.07) + vec3(0.0, 0.0, -time * 2.6)) / 0.9375;
			float bar = mix(0.22, 0.72, clamp(up, 0.0, 1.0)) + 0.25 * max(up - 1.0, 0.0);
			float lump = smoothstep(bar, bar + 0.1, flow);
			float density = falloff * mix(lump, 1.0, bottom) * rooted * mix(1.4, 2.5, bottom);
			if (density <= 0.001)
			{
				continue;
			}
			// Strands running up fast, as the brazier's, all the way down:
			// bright tongues, orange and dark red between them (the user's
			// wish: colours, not a pale patch); hotter in the middle and low
			// down, never all white.
			float strands = fireFbm4(vec3(across * 0.25, h * 0.06 - time * 5.0)) / 0.9375;
			float streak = mix(0.35, 1.25, smoothstep(0.3, 0.75, strands));
			float hot = 0.5 + 0.35 * falloff * (1.0 - 0.6 * clamp(up, 0.0, 1.0));
			float heat = clamp(hot * streak * (0.8 + 0.4 * flow), 0.0, 1.0);
			float soot = smoothstep(0.5, 1.0, up) * (1.0 - smoothstep(bar + 0.05, bar + 0.3, flow));
			vec3 colour = mix(fireColour(heat), vec3(0.07, 0.045, 0.03), clamp(soot * 0.85, 0.0, 1.0));
			// Light given and taken by the same share, as the brazier's, so
			// that a thick flame shows its colour, never brighter (the user's
			// wish: it was too bright).
			float taken = 1.0 - exp(-density * stride * mix(0.22, 0.5, soot));
			light += colour * taken * through;
			through *= 1.0 - taken;
			if (through < 0.02)
			{
				break;
			}
			continue;
		}
		// The flame: round the rag thin; over the top leaving its mouth (the
		// rag's top, a cup's opening), widening to its body soon above it and
		// narrowing as it rises, swayed and torn into tongues by noise
		// drifting up. A pile (a campfire's logs) burns all over in one
		// body: from its bottom, as wide as the pile, narrowing up to the
		// tip, thin low down for the logs to show through; swaying more and
		// torn wider than a torch's.
		// A cup's flame on a dome (the iron torch's knob): its base arched
		// over the seat, highest in the middle, its height from there.
		float domeR = max(u_fireMouth.y, 1.0);
		h -= pile ? 0.0 : dome * max(1.0 - (r * r) / (domeR * domeR), 0.0);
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
			// Not below its floor in the pictures: behind the stones in
			// front of a pile (the user's choice).
			float pictureColumn = u_fireSheet.w + dot(q.xy, u_fireForm.zw);
			density *= smoothstep(-0.5, 0.5, fireFloor(pictureColumn) - (u_fireSheet.z - q.z));
			if (pile)
			{
				// A pile's flame as the brazier's (the user's wish), where it
				// burned before: strands running up fast, bright tongues,
				// orange and dark red between them, hotter in the middle and
				// low down, never all white; light given and taken by the
				// same share, never brighter than its colour.
				float strands = fireFbm4(vec3(q.xy * 0.25, h * 0.06 - time * 5.0)) / 0.9375;
				float streak = mix(0.35, 1.25, smoothstep(0.3, 0.75, strands));
				float flick = fireFbm4(q * vec3(0.25, 0.25, 0.18) + vec3(0.0, 0.0, -time * 4.0)) / 0.9375;
				float hot = 0.45 + 0.4 * body * (1.0 - 0.6 * rise);
				float heat = clamp(hot * streak * (0.8 + 0.4 * flick), 0.0, 1.0);
				float taken = 1.0 - exp(-density * stride * 0.3);
				light += fireColour(heat) * taken * through;
				through *= 1.0 - taken;
				if (through < 0.02)
				{
					break;
				}
				continue;
			}
			float core = 0.22 * (1.0 - rise) * (1.0 - rise) * mix(0.3, 1.0, grown);
			float heat = clamp(density * 0.95 * (1.0 - rise * 0.6) + core, 0.0, 1.0);
			light += fireColour(heat) * density * 0.9 * through * stride;
			through *= exp(-density * stride * 0.22);
			if (through < 0.02)
			{
				break; // nothing behind shows any more
			}
		}
	}
	gl_FragColor = vec4(light, 1.0 - through);
	gl_FragDepth = fireDepth(dir, first < 0.0 ? at : first);
}
