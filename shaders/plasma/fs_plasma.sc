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
// away and cooling toward its end. A lump of flame (Fire Bolt's, after its
// original's pictures) is the same fire without the rock: a white hot
// heart, ragged tongues torn back fast and flickering. A rising burst (Fire
// Bolt's) grows up from where it hit as a bush of flame tongues, then dies
// into sparks drifting up and out. Out: the light (premultiplied) and how
// much it covers.

#include <bgfx_shader.sh>

uniform vec4 u_ballAt;    // xyz: the ball's middle, w: its radius (map units)
uniform vec4 u_ballEye;   // xyz: the eye, w: seconds (this ball's own)
uniform vec4 u_ballBurst; // x: a burst's age (0 to 1), below 0 one flying; y: the look; z: a flash; w: the reach
uniform vec4 u_ballWay;   // xyz: where it flies (a unit vector, or none), w: its tail, in radii

// The looks (render::FireEffects' BallLook).
#define LOOK_ROCK 1.0
#define LOOK_FLAME 2.0
#define LOOK_RISE 3.0
#define LOOK_ENGULF 4.0

#define BALL_STEPS 24
#define ROCK_STEPS 40
// A lump of flame (Fire Bolt) fewer: monsters cast it in volleys, and each
// step of its three kinds of fire is dear (the user's choice: simpler).
#define FLAME_STEPS 24
#define RISE_STEPS 48
// The rock's size within its fire, and the fire's width round it.
#define ROCK_RADIUS 0.42
#define ROCK_FIRE 0.85
// How far below the middle a rising burst stands on where it hit
// (render::FireEffects' kRiseLift).
#define RISE_BASE 0.3
// A lump of flame's boiling heart.
#define FLAME_HEART 0.45
// A fire engulfing a monster, in halves of its height: how far below the
// middle drawn the monster's middle stands (render::FireEffects'
// kEngulfLift), how high over its middle the drop's tip reaches as it
// wraps it (its feet at -1, its head at 1), and how high the fire has gone
// when it is gone.
#define ENGULF_LIFT 0.3
#define ENGULF_TOP 1.6
#define ENGULF_OFF 2.0
// How far its torn edge reaches out of its drop (against its width), below
// its foot and over its tongues' middle height: where the ray is worked out.
#define ENGULF_EDGE 1.2
#define ENGULF_BELOW 0.3
#define ENGULF_ABOVE 1.0
#define ENGULF_STEPS 16
#define EMBERS 12

#include "fire.sh"

// A fire engulfing a monster, `age` of its life gone: how high its foot has
// lifted off the ground and its tongues' middle height reach (in halves of
// the monster's height about its middle).
vec2 engulfSpan(float age)
{
	float head = mix(-1.0, ENGULF_TOP, smoothstep(0.0, 0.5, age)) + (ENGULF_OFF - ENGULF_TOP) * smoothstep(0.5, 1.0, age);
	float foot = mix(-1.1, ENGULF_OFF, smoothstep(0.3, 1.0, age));
	return vec2(foot, head);
}

// A fire engulfing a monster at `m` (in halves of its height about its
// middle), `age` of its life gone, `wide` its widest half against that:
// its density and heat. One sweep up: the fire bursts out under its feet,
// its tongues shoot up over its head within half its life, while its foot
// lifts off the ground behind them from a third of it, so that the whole
// fire rises off the monster and is gone over its head. Not one blob:
// strands of flame twisting up its skin (ridged noise drawn out upward,
// warped sideways), each tongue's tip its own height round it; white hot
// at its foot and in its brightest strands, orange and red higher up, its
// tips burning out dark as soot.
vec2 engulfFire(vec3 m, float age, float time, float wide)
{
	float climb = smoothstep(0.0, 0.5, age);
	vec2 span = engulfSpan(age);
	float foot = span.x;
	float head = span.y;
	// A drop wrapping it: round at its foot, tapering over its head; nothing
	// to work out beyond its widest edge (engulfSpan's margins).
	float s = clamp((m.z + 1.0) / (ENGULF_TOP + 1.0), 0.0, 1.0);
	float bulb = (0.4 - s) / 0.42;
	float shape = s < 0.4 ? sqrt(max(1.0 - bulb * bulb, 0.0)) : 0.25 + 0.75 * pow(max((1.0 - s) / 0.6, 0.0), 0.8);
	float width = wide * shape;
	if (length(m.xy) > width * ENGULF_EDGE || m.z < foot - ENGULF_BELOW || m.z > head + ENGULF_ABOVE)
	{
		return vec2(0.0, 0.0);
	}
	// Turned about its middle by a slow field, so that the strands twist as
	// they go up.
	float twist = (fireFbm2(vec3(m.xy * 1.6, m.z * 0.9 - time * 2.2) + vec3(3.0, 8.0, 1.0)) - 0.375) * 2.4;
	vec2 at = vec2(m.x * cos(twist) - m.y * sin(twist), m.x * sin(twist) + m.y * cos(twist));
	float side = length(at);
	float scale = 3.2 / max(wide, 0.5);
	float n = fireFbm2(vec3(at * scale, m.z * 1.3 - time * 6.0) + vec3(5.0, 2.0, 9.0)) * 1.2;
	float strand = 1.0 - abs(2.5 * fireFbm2(vec3(at * scale * 1.6, m.z * 0.8 - time * 7.5) + vec3(1.0, 13.0, 4.0)) - 1.0);
	// Each tongue's tip its own height round the monster.
	vec2 facing = at / max(side, 0.001);
	float tip = fireFbm2(vec3(facing * 1.8, time * 1.7) + vec3(7.0, 3.0, 5.0));
	float top = head + 1.2 * (tip - 0.4) * climb;
	float band = clamp((m.z - foot) / max(top - foot, 0.05), 0.0, 1.0);
	float edge = width * (0.6 + 1.2 * (n - 0.45));
	float density = smoothstep(edge, edge * 0.5, side);
	// Its inside thinner than its skin, so that it wraps the monster.
	density *= mix(0.3, 1.0, smoothstep(edge * 0.25, edge * 0.8, side));
	// Between its lifting foot and its tongues' tips, torn at both.
	density *= smoothstep(foot - 0.1, foot + 0.25, m.z + 0.4 * (n - 0.45)) *
		smoothstep(top, top - 0.45, m.z + 0.5 * (n - 0.45)) * smoothstep(-1.08, -0.95, m.z);
	density *= mix(0.25, 1.5, strand);
	float heat = 0.85 - 0.95 * band - 0.3 * side / max(width, 0.01) + 1.1 * (strand - 0.55) + 0.7 * (n - 0.45) +
		0.25 * (1.0 - smoothstep(0.0, 0.25, age)) - 0.35 * smoothstep(0.55, 1.0, age);
	return vec2(density * 0.8, heat);
}

// The embers of a fire engulfing a monster, seen along the ray from `from`
// along `dir` (in halves of its height about its middle, `wide` its widest
// half against that): flung up off it as it burns, drifting and slowing,
// each from yellow through red to dark as its own life goes. Their light
// (premultiplied) and how much they cover.
vec4 engulfEmbers(vec3 from, vec3 dir, float age, float wide)
{
	vec3 light = vec3(0.0, 0.0, 0.0);
	float cover = 0.0;
	for (int k = 0; k < EMBERS; ++k)
	{
		float f = float(k);
		vec3 roll = vec3(fireLattice(vec3(f, 2.0, 5.0)), fireLattice(vec3(f, 7.0, 3.0)),
			fireLattice(vec3(f, 13.0, 11.0)));
		float start = 0.1 + 0.45 * roll.z;
		float own = (age - start) / 0.45;
		if (own <= 0.0 || own >= 1.0)
		{
			continue;
		}
		float turn = 6.28318 * roll.x;
		vec3 away = vec3(cos(turn), sin(turn), 0.0);
		float gone = 1.0 - (1.0 - own) * (1.0 - own);
		vec3 at = away * wide * (0.6 + 0.6 * gone) + vec3(0.0, 0.0, mix(-0.7, 0.8, roll.y) + 1.4 * gone) -
			vec3(0.0, 0.0, ENGULF_LIFT);
		at.xy += 0.15 * vec2(sin(own * 9.0 + f), cos(own * 7.0 + f));
		float t = max(dot(at - from, dir), 0.0);
		float d = length(from + dir * t - at);
		float spot = smoothstep(0.04, 0.0, d);
		float glow = 0.3 * exp(-d * 28.0);
		float heat = 0.9 * (1.0 - own);
		vec3 colour = fireColour(heat) * (0.5 + 2.4 * heat);
		float seen = clamp(spot + glow, 0.0, 1.0) * (1.0 - smoothstep(0.8, 1.0, own));
		light += colour * seen * (1.0 - cover);
		cover += seen * spot * (1.0 - cover);
	}
	return vec4(light, cover);
}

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

// A rising burst at `q` (its foot where it hit, up z), `age` of its life
// gone: its density and heat. A white hot flare where it hit, a tongue
// shooting up out of it and spreading into a bush of tongues widest high
// up, torn by noise rising fast; gone by half its life, its sparks
// (riseSparks) outliving it.
vec2 riseFire(vec3 q, float age, float time)
{
	float tall = mix(0.35, 1.7, smoothstep(0.0, 0.3, age));
	float z = q.z / tall;
	float side = length(q.xy);
	float n = fireFbm4(vec3(q.xy * 3.4, q.z * 2.2 - time * 7.0) + vec3(3.0, 1.0, 0.0));
	float width = tall * (0.14 + 0.5 * pow(sin(3.14159 * clamp(z * 0.8, 0.0, 1.0)), 0.7));
	float edge = width * (0.55 + 1.3 * (n - 0.4));
	float density = smoothstep(edge, edge * 0.45, side) * smoothstep(1.0, 0.7, z + 0.35 * (n - 0.45)) *
		smoothstep(-0.08, 0.04, q.z);
	density *= 1.0 - smoothstep(0.3, 0.55, age);
	float heat = 1.05 - 0.75 * clamp(z, 0.0, 1.0) - 0.4 * side / max(width, 0.01) + 1.2 * (n - 0.45) - 0.6 * age;
	// The flare where it hit, gone within a fifth of its life.
	float flare = (1.0 - smoothstep(0.0, 0.2, age)) * smoothstep(0.55, 0.1, length(q) + 0.3 * (n - 0.45));
	if (flare > density)
	{
		density = flare * 2.0;
		heat = 1.0;
	}
	return vec2(density, heat);
}

// The sparks of a rising burst, seen along the ray from `from` along `dir`
// (its foot where it hit, up z): flung from there every way, slowing as
// they go and falling, each from white through yellow and red to black as
// its own life goes, a point of light and a little glow round it. Their
// light (premultiplied) and how much they cover.
#define SPARKS 40
vec4 riseSparks(vec3 from, vec3 dir, float age)
{
	vec3 light = vec3(0.0, 0.0, 0.0);
	float cover = 0.0;
	for (int k = 0; k < SPARKS; ++k)
	{
		float f = float(k);
		vec3 roll = vec3(fireLattice(vec3(f, 1.0, 3.0)), fireLattice(vec3(f, 5.0, 7.0)),
			fireLattice(vec3(f, 11.0, 13.0)));
		float start = 0.15 * roll.z;
		float own = (age - start) / (1.0 - start);
		if (own <= 0.0 || own >= 1.0)
		{
			continue;
		}
		// Every way: an even point on the sphere from two rolls.
		float up = 2.0 * roll.x - 1.0;
		float turn = 6.28318 * roll.y;
		float level = sqrt(max(1.0 - up * up, 0.0));
		vec3 way = vec3(level * cos(turn), level * sin(turn), up);
		float speed = 1.0 + 0.9 * fireLattice(vec3(f, 17.0, 19.0));
		float gone = 1.0 - (1.0 - own) * (1.0 - own);
		vec3 at = way * speed * gone - vec3(0.0, 0.0, 0.7 * own * own);
		float t = max(dot(at - from, dir), 0.0);
		float d = length(from + dir * t - at);
		float spot = smoothstep(0.045, 0.0, d);
		float glow = 0.35 * exp(-d * 30.0);
		float heat = 1.0 - own;
		vec3 colour = fireColour(heat) * (0.4 + 2.6 * heat);
		float seen = clamp(spot + glow, 0.0, 1.0) * (1.0 - smoothstep(0.85, 1.0, own));
		light += colour * seen * (1.0 - cover);
		cover += seen * spot * (1.0 - cover);
	}
	return vec4(light, cover);
}

// The tongues of a lump of flame (its middle at 0, `back` the way it leaves
// behind): each shoots out of the heart a way of its own, rather back than
// ahead, and dies, new ones after it. Each one's way and length (xyz, w) and
// how much of it is left (its fade), the same along a ray.
#define TONGUES 6
vec4 tongueWay(int k, vec3 back, float time)
{
	float cycle = time * 5.0 + float(k) / float(TONGUES);
	vec3 id = vec3(floor(cycle), float(k), 3.0);
	vec3 way = vec3(fireLattice(id), fireLattice(id + vec3(0.0, 17.0, 0.0)),
		fireLattice(id + vec3(0.0, 0.0, 29.0))) * 2.0 - 1.0;
	return vec4(normalize(way + back * 0.9 + vec3(0.0, 0.0, 0.3)), 0.4 + 0.7 * fract(cycle));
}

// The density and heat at `p` of a tongue of way and length `way`, `fade`
// of it left.
vec2 tongueAt(vec3 p, vec4 way, float fade)
{
	float t = clamp(dot(p, way.xyz), 0.0, way.w);
	float d = length(p - way.xyz * t);
	float width = 0.2 * (1.0 - t / way.w) * fade + 0.015;
	return vec2(smoothstep(width, width * 0.3, d) * fade, 1.0 - 0.8 * t / way.w);
}

void main()
{
	vec3 eye = u_ballEye.xyz;
	float time = u_ballEye.w;
	float reach = u_ballBurst.w;
	float look = u_ballBurst.y;
	bool rock = abs(look - LOOK_ROCK) < 0.5;
	bool flame = abs(look - LOOK_FLAME) < 0.5;
	bool rise = abs(look - LOOK_RISE) < 0.5;
	bool engulf = abs(look - LOOK_ENGULF) < 0.5;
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
	float age = u_ballBurst.x;
	int steps = rise ? RISE_STEPS : rock ? ROCK_STEPS : flame ? FLAME_STEPS : engulf ? ENGULF_STEPS : BALL_STEPS;
	if (engulf)
	{
		// Only where its fire may be now: within the upright cylinder round
		// its drop, between its foot and its tongues' tips. A ray missing it
		// still meets the embers.
		vec2 span = engulfSpan(age) - vec2(ENGULF_LIFT + ENGULF_BELOW, ENGULF_LIFT - ENGULF_ABOVE);
		float wall = u_ballWay.w * ENGULF_EDGE;
		float flat2 = dot(dir.xy, dir.xy);
		float across = dot(from.xy, dir.xy);
		float off = dot(from.xy, from.xy) - wall * wall;
		float meet = across * across - flat2 * off;
		if (flat2 > 1.0e-6 && meet > 0.0)
		{
			float wide2 = sqrt(meet);
			near = max(near, (-across - wide2) / flat2);
			far = min(far, (-across + wide2) / flat2);
		}
		else if (off > 0.0)
		{
			far = near;
		}
		if (abs(dir.z) > 1.0e-6)
		{
			float one = (span.x - from.z) / dir.z;
			float two = (span.y - from.z) / dir.z;
			near = max(near, min(one, two));
			far = min(far, max(one, two));
		}
		else if (from.z < span.x || from.z > span.y)
		{
			far = near;
		}
		if (far <= near)
		{
			steps = 0;
			far = near;
		}
	}
	float stride = (far - near) / float(max(steps, 1));
	bool burst = age >= 0.0;
	bool flash = burst && u_ballBurst.z > 0.5;
	// The way a rock's fire streams: back from where it flies, else up.
	vec3 back = length(u_ballWay.xyz) > 0.5 ? -u_ballWay.xyz : vec3(0.0, 0.0, 1.0);
	float tail = max(u_ballWay.w, 0.01);
	vec4 ways[TONGUES];
	float fades[TONGUES];
	for (int k = 0; k < TONGUES; ++k)
	{
		ways[k] = flame ? tongueWay(k, back, time) : vec4(0.0, 0.0, 1.0, 1.0);
		fades[k] = sin(3.14159 * (ways[k].w - 0.4) / 0.7);
	}
	vec3 light = vec3(0.0, 0.0, 0.0);
	float through = 1.0;
	// An engulfing fire takes few steps, each pixel's put off by its own
	// share of one, so that their layers blur into grain rather than bands.
	float shift = engulf ? fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) : 0.5;
	for (int i = 0; i < RISE_STEPS; ++i)
	{
		if (i >= steps)
		{
			break;
		}
		vec3 p = from + dir * (near + (float(i) + shift) * stride);
		float r = length(p);
		float density = 0.0;
		float heat = 0.0;
		if (rise)
		{
			vec2 fire = riseFire(p + vec3(0.0, 0.0, RISE_BASE), age, time);
			density = fire.x;
			heat = fire.y;
		}
		else if (engulf)
		{
			vec2 fire = engulfFire(p + vec3(0.0, 0.0, ENGULF_LIFT), age, time, u_ballWay.w);
			density = fire.x;
			heat = fire.y;
		}
		else if (rock || flame)
		{
			// The rock, lumpy, hides what is behind it.
			if (rock && r < ROCK_RADIUS * (1.0 + 0.25 * (fireFbm2(p * 3.0 + vec3(1.0, 4.0, 8.0)) - 0.5)))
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
			// A lump of flame's tongues finer, faster and torn harder: two
			// octaves of noise, scaled to four's middle and reach, and none
			// where its torn edge cannot reach (1.23 of the width at most).
			float n = 0.45;
			if (!flame)
			{
				n = fireFbm4(p * 2.4 - back * time * 5.0 + vec3(0.0, 7.0, 3.0));
			}
			else if (along < 1.0 && side < width * 1.25)
			{
				n = 1.25 * fireFbm2(p * 3.4 - back * time * 8.0 + vec3(0.0, 7.0, 3.0));
			}
			float edge = width * (flame ? 0.55 + 1.4 * (n - 0.45) : 0.7 + 0.9 * (n - 0.45));
			density = flame && (along >= 1.0 || side >= width * 1.25) ? 0.0
				: smoothstep(edge, edge * 0.4, side) * smoothstep(1.0, 0.55, along);
			heat = 1.0 - 0.85 * along - 0.5 * side / max(width, 0.01) + 1.2 * (n - 0.45);
			if (rock)
			{
				// Thin in front, so that the rock shows through it.
				density *= t < 0.0 ? 0.35 : mix(0.5, 1.0, smoothstep(0.0, 0.5, t));
			}
			else
			{
				// Its trail of fire thinner, behind a heart that boils as a
				// fireball's, smaller, and tongues shooting out of it.
				density *= 0.6;
				// The heart's churning only where its rim may reach (its
				// boil at most 1.4), the tongues only within their reach.
				if (r < FLAME_HEART * 1.5)
				{
					float boil = (ballChurn(p * 2.2, time * 1.4) - 0.47) * 2.6;
					float rim = FLAME_HEART * (1.0 + 0.35 * boil);
					float heart = smoothstep(rim, rim - 0.15, r);
					if (heart * 1.5 > density)
					{
						density = heart * 1.5;
						heat = 0.9 - 0.6 * r / FLAME_HEART + 0.9 * boil + 0.25;
					}
				}
				if (r < 1.35)
				{
					for (int k = 0; k < TONGUES; ++k)
					{
						vec2 one = tongueAt(p, ways[k], fades[k]);
						if (one.x > density)
						{
							density = one.x;
							heat = one.y;
						}
					}
				}
			}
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
	if (rise)
	{
		// The sparks over the flame, from where it hit.
		vec4 sparks = riseSparks(from + vec3(0.0, 0.0, RISE_BASE), dir, age);
		light = sparks.rgb + light * (1.0 - sparks.a);
		through *= 1.0 - sparks.a;
	}
	else if (engulf)
	{
		// The embers flung up off the burning monster.
		vec4 embers = engulfEmbers(from, dir, age, u_ballWay.w);
		light = embers.rgb + light * (1.0 - embers.a);
		through *= 1.0 - embers.a;
	}
	gl_FragColor = vec4(light, 1.0 - through);
}
