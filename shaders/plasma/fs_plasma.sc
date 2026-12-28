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
// breaking up into lumps that fade. Out: the light (premultiplied) and how
// much it covers.

#include <bgfx_shader.sh>

uniform vec4 u_ballAt;  // xyz: the ball's middle, w: its radius (map units)
uniform vec4 u_ballEye; // xyz: the eye, w: seconds (this ball's own)
uniform vec4 u_ballBurst; // x: a burst's age (0 to 1); below 0, a ball flying

#define BALL_STEPS 24
// How far its boiling edge may stand out of its radius (render::FireEffects'
// kBallReach).
#define BALL_REACH 1.3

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

void main()
{
	vec3 eye = u_ballEye.xyz;
	float time = u_ballEye.w;
	vec3 dir = normalize(v_world - eye);
	vec3 from = (eye - u_ballAt.xyz) / u_ballAt.w;
	// Where the ray meets the sphere its edge may reach.
	float b = dot(from, dir);
	float c = dot(from, from) - BALL_REACH * BALL_REACH;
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
	float stride = (far - near) / float(BALL_STEPS);
	float age = u_ballBurst.x;
	bool burst = age >= 0.0;
	vec3 light = vec3(0.0, 0.0, 0.0);
	float through = 1.0;
	for (int i = 0; i < BALL_STEPS; ++i)
	{
		vec3 p = from + dir * (near + (float(i) + 0.5) * stride);
		float r = length(p);
		// The churning heaves the surface and heats the inside: its swings
		// strong, so that hot and dark lumps stand apart.
		float churn = ballChurn(p, time);
		float boil = (churn - 0.47) * 2.6;
		float edge = 1.0 + 0.25 * boil;
		float density = smoothstep(edge, edge - 0.3, r);
		float flare = 0.0;
		if (burst)
		{
			// Its heart thins as it swells; then it breaks up, the cooler
			// lumps going first.
			density *= mix(1.0, smoothstep(0.1, 0.7, r), age);
			density *= clamp((1.0 - age) * 1.8 + boil * age * 1.6, 0.0, 1.0);
			flare = 0.45 * (1.0 - age) * (1.0 - age) - 0.9 * age;
		}
		if (density > 0.0)
		{
			float heat = 0.95 - 0.7 * r + 1.1 * boil + flare;
			heat = clamp(heat, 0.0, 1.0);
			vec3 colour = fireColour(heat) * (1.4 + 1.4 * heat);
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
