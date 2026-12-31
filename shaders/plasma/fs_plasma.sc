$input v_world

// A ball of plasma (a fireball flying; render::FireEffects::drawBalls,
// 05-rendering.md, the user's wish): a lump of fire that does not burn
// upward but boils, its surface heaving out and in all round, its inside
// churning hard and fast: lumps of heat well up from its heart and swell
// outward as they fade, new ones rising behind them, never drifting one way.
// Two layers of noise, half a cycle apart, each zoomed out from the middle
// over its cycle and given a new place in the noise at its start,
// crossfaded so that neither is seen jumping; their sum warped by a slower
// field, so that the lumps twist as they go. White hot at its heart, orange
// and dark red toward its ragged edge. Worked out along the ray from the eye
// through this pixel, in units of the ball's radius about its middle: its
// light added up as the ray goes through, what is behind taken by it as it
// thickens. A burst of such a ball (u_ballBurst.x its age, 0 to 1) is the
// same fire swelling as drawn larger: white hot as it flares, cooling to
// orange and dark red as its life goes, its heart thinning first, then
// breaking up into lumps that fade; one that flashes (u_ballBurst.z, a
// meteor's) opens white with a cold blue rim, as the original's picture.
// A burning rock (u_ballBurst.y, Meteor Shower's; the user's design) is a
// dark rock glowing through its cracks, wrapped thinly in fire in front and
// trailing a tongue of it back from where it flies (u_ballWay), streaming
// away and cooling toward its end. Out: the light (premultiplied) and how
// much it covers.

#include <bgfx_shader.sh>

uniform vec4 u_ballAt;    // xyz: the ball's middle, w: its radius (map units)
uniform vec4 u_ballEye;   // xyz: the eye, w: seconds (this ball's own)
uniform vec4 u_ballBurst; // x: a burst's age (0 to 1), below 0 one flying; y: a rock; z: a flash; w: the reach
uniform vec4 u_ballWay;   // xyz: where a rock flies (a unit vector, or none), w: its tail, in radii

#define BALL_STEPS 24
#define ROCK_STEPS 40
// The rock's size within its fire, and the fire's width round it.
#define ROCK_RADIUS 0.42
#define ROCK_FIRE 0.85

#include "fire.sh"

// One layer of the churning at `p` at `time`, `shift` its place in its cycle
// (0 or 0.5): the noise zoomed out from the middle as its cycle goes (lumps
// swelling outward), a new place in the noise each cycle; and its weight, 0
// at the cycle's ends, where it moves on.
vec2 ballLayer(vec3 p, float time, float shift)
{
	float cycle = time * 1.7 + shift;
	float phase = fract(cycle);
	float turn = floor(cycle);
	vec3 place = vec3(fireLattice(vec3(turn, 3.0, 7.0)), fireLattice(vec3(turn, 11.0, 5.0)),
		fireLattice(vec3(turn, 13.0, 17.0))) * 40.0;
	float value = fireFbm4(p * (3.6 - 2.0 * phase) + place);
	return vec2(value, 1.0 - abs(2.0 * phase - 1.0));
}

// How the ball churns at `p`: about 0.47 on the whole.
float ballChurn(vec3 p, float time)
{
	vec3 twist = vec3(fireFbm2(p * 1.9 + vec3(0.0, 0.0, time * 0.9)),
		fireFbm2(p * 1.9 + vec3(19.0, 0.0, -time * 0.8)),
		fireFbm2(p * 1.9 + vec3(0.0, 37.0, time * 0.7))) - 0.375;
	vec3 q = p + twist * 1.3;
	vec2 one = ballLayer(q, time, 0.0);
	vec2 two = ballLayer(q, time, 0.5);
	return (one.x * one.y + two.x * two.y) / max(one.y + two.y, 0.001);
}

// The rock's colour where the ray meets it at `p`, `back` the way its fire
// streams: near black, its side toward the fire lit by it, its cracks
// glowing hot.
vec3 rockColour(vec3 p, vec3 back)
{
	vec3 n = normalize(p);
	float crack = abs(fireFbm4(p * 7.0 + vec3(5.0, 9.0, 2.0)) - 0.5);
	float glow = smoothstep(0.07, 0.0, crack);
	vec3 dark = vec3(0.07, 0.05, 0.045) * (0.5 + 0.9 * max(dot(n, back), 0.0));
	return dark + fireColour(0.8) * glow * 2.4;
}

void main()
{
	vec3 eye = u_ballEye.xyz;
	float time = u_ballEye.w;
	float reach = u_ballBurst.w;
	bool rock = u_ballBurst.y > 0.5;
	vec3 dir = normalize(v_world - eye);
	vec3 from = (eye - u_ballAt.xyz) / u_ballAt.w;
	// Where the ray meets the sphere its edge may reach.
	float b = dot(from, dir);
	float c = dot(from, from) - reach * reach;
	float h = b * b - c;
	if (h <= 0.0)
	{
		discard;
	}
	float root = sqrt(h);
	float near = max(-b - root, 0.0);
	float far = -b + root;
	if (far <= near)
	{
		discard;
	}
	int steps = rock ? ROCK_STEPS : BALL_STEPS;
	float stride = (far - near) / float(steps);
	float age = u_ballBurst.x;
	bool burst = age >= 0.0;
	bool flash = burst && u_ballBurst.z > 0.5;
	// The way a rock's fire streams: back from where it flies, else up.
	vec3 back = length(u_ballWay.xyz) > 0.5 ? -u_ballWay.xyz : vec3(0.0, 0.0, 1.0);
	float tail = max(u_ballWay.w, 0.01);
	vec3 light = vec3(0.0, 0.0, 0.0);
	float through = 1.0;
	for (int i = 0; i < ROCK_STEPS; ++i)
	{
		if (i >= steps)
		{
			break;
		}
		vec3 p = from + dir * (near + (float(i) + 0.5) * stride);
		float r = length(p);
		float density = 0.0;
		float heat = 0.0;
		if (rock)
		{
			// The rock, lumpy, hides what is behind it.
			float lump = ROCK_RADIUS * (1.0 + 0.25 * (fireFbm2(p * 3.0 + vec3(1.0, 4.0, 8.0)) - 0.5));
			if (r < lump)
			{
				light += rockColour(p, back) * through;
				through = 0.0;
				break;
			}
			// Its fire: round in front, a tongue back along `back` to the
			// tail's end, torn by noise streaming back fast.
			float t = dot(p, back);
			float side = length(p - back * t);
			float along = clamp(t / tail, 0.0, 1.0);
			float width = t < 0.0 ? sqrt(max(ROCK_FIRE * ROCK_FIRE - t * t, 0.0))
				: ROCK_FIRE * (1.0 - 0.8 * along);
			float n = fireFbm4(p * 2.4 - back * time * 5.0 + vec3(0.0, 7.0, 3.0));
			float edge = width * (0.7 + 0.9 * (n - 0.45));
			density = smoothstep(edge, edge * 0.4, side) * smoothstep(1.0, 0.55, along);
			// Thin in front, so that the rock shows through it.
			density *= t < 0.0 ? 0.35 : mix(0.5, 1.0, smoothstep(0.0, 0.5, t));
			heat = 1.0 - 0.85 * along - 0.5 * side / max(width, 0.01) + 1.2 * (n - 0.45);
		}
		else
		{
			// The churning heaves the surface and heats the inside: its
			// swings strong, so that hot and dark lumps stand apart.
			float churn = ballChurn(p, time);
			float boil = (churn - 0.47) * 2.6;
			float edge = 1.0 + 0.25 * boil;
			density = smoothstep(edge, edge - 0.3, r);
			float flare = 0.0;
			if (burst)
			{
				// Its heart thins as it swells; then it breaks up, the
				// cooler lumps going first.
				density *= mix(1.0, smoothstep(0.1, 0.7, r), age);
				density *= clamp((1.0 - age) * 1.8 + boil * age * 1.6, 0.0, 1.0);
				flare = 0.45 * (1.0 - age) * (1.0 - age) - 0.9 * age;
			}
			heat = 0.95 - 0.7 * r + 1.1 * boil + flare;
		}
		// A flash: white at first, its rim cold blue, gone within a fifth
		// of the burst's life.
		float white = flash ? pow(clamp(1.0 - age / 0.2, 0.0, 1.0), 2.0) : 0.0;
		if (white > 0.0)
		{
			density = max(density, white * smoothstep(1.0, 0.3, r));
		}
		if (density > 0.0)
		{
			heat = clamp(heat, 0.0, 1.0);
			vec3 colour = fireColour(heat) * (1.4 + 1.4 * heat);
			vec3 blaze = mix(vec3(2.6, 2.6, 2.6), vec3(1.0, 1.5, 2.8), smoothstep(0.4, 1.0, r));
			colour = mix(colour, blaze, white);
			float taken = 1.0 - exp(-density * stride * 5.0);
			light += colour * taken * through;
			through *= 1.0 - taken;
			if (through < 0.02)
			{
				break;
			}
		}
	}
	gl_FragColor = vec4(light, 1.0 - through);
}
