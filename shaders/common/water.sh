// Our own water (05-rendering.md), for the sea behind the world
// (shaders/sky) and the water of the map, its wells and fountains
// (shaders/world): waves running with the wind, the sky mirrored in them
// (sky.sh, included before), more of it the lower the eye looks across;
// the sun glittering on the ripples; the foam on the shore as hard as the
// wind.

uniform vec4 u_water; // x: 1 for water (the world's), y: seconds, zw: whither the wind blows, as long as it is hard
uniform vec4 u_eye;   // xyz: the camera; w: (the sky's) the brightness of the sea and the fog
uniform vec4 u_waterColour; // rgb: the water's own colour, its texture's mean (its pattern is not drawn)

// The slope along `way` of one train of waves `len` map units long and
// `steep` steep at `at`, `seconds` on, seen from `far` away: the short ones
// fade far off, where a pixel would hold many of them. They run as deep
// water's do.
float wave(vec2 at, vec2 way, float len, float steep, float far, float seconds)
{
	float k = 6.2831853 / len;
	float fade = 1.0 - smoothstep(len * 12.0, len * 40.0, far);
	return steep * fade * cos(k * dot(way, at) - sqrt(600.0 * k) * seconds);
}

// The normal at `at` (map units), seen from `far` away, of waves `seconds`
// on running about `wind` (a unit vector), as high as `hard` asks.
vec3 wavesNormal(vec2 at, float far, vec2 wind, float hard, float seconds)
{
	vec2 side = vec2(-wind.y, wind.x);
	vec2 slope = vec2_splat(0.0);
	vec2 way = wind;
	slope += way * wave(at, way, 1400.0, 0.05, far, seconds);
	way = 0.94 * wind + 0.34 * side;
	slope += way * wave(at, way, 870.0, 0.045, far, seconds);
	way = 0.87 * wind - 0.5 * side;
	slope += way * wave(at, way, 530.0, 0.04, far, seconds);
	way = 0.6 * wind + 0.8 * side;
	slope += way * wave(at, way, 310.0, 0.035, far, seconds);
	way = 0.77 * wind - 0.64 * side;
	slope += way * wave(at, way, 170.0, 0.03, far, seconds);
	way = 0.31 * wind + 0.95 * side;
	slope += way * wave(at, way, 95.0, 0.025, far, seconds);
	way = 0.9 * wind + 0.44 * side;
	slope += way * wave(at, way, 57.0, 0.02, far, seconds);
	return normalize(vec3(-slope * (0.35 + 0.75 * hard), 1.0));
}

// The normal of the water at `at` (map units), seen from `far` away: the
// waves of the weather's wind.
vec3 waveNormal(vec2 at, float far)
{
	float hard = length(u_water.zw);
	vec2 wind = hard > 0.001 ? u_water.zw / hard : vec2(1.0, 0.0);
	return wavesNormal(at, far, wind, hard, u_water.y);
}

// The height of a river's ripples at `at` flowing `down` (a unit
// vector): short ripples, their crests broken and across the current.
float streaks(vec2 at, vec2 down)
{
	vec2 side = vec2(-down.y, down.x);
	return fbm(vec2(dot(at, down) / 18.0, dot(at, side) / 55.0));
}

// The slope of the streaks at `at`.
vec2 streaksSlope(vec2 at, vec2 down)
{
	const float apart = 4.0;
	float here = streaks(at, down);
	return vec2(streaks(at + vec2(apart, 0.0), down) - here, streaks(at + vec2(0.0, apart), down) - here) / apart;
}

// The normal of a river's water at `at` flowing `down` (a unit vector),
// seen from `far` away: short ripples carried down by the current, two of
// them half a while apart, each let go and taken anew as the other is
// seen, so that none stretches; low and short, so that the sky in them
// does not run in broad bands; smooth far off.
vec3 riverNormal(vec2 at, float far, vec2 down)
{
	const float period = 2.0; // seconds
	const float speed = 70.0; // map units a second
	float first = fract(u_water.y / period);
	float second = fract(u_water.y / period + 0.5);
	vec2 one = streaksSlope(at - down * (speed * period * first), down);
	vec2 other = streaksSlope(at - down * (speed * period * second), down);
	float fade = 1.0 - smoothstep(800.0, 3000.0, far);
	vec2 slope = mix(other, one, 1.0 - abs(2.0 * first - 1.0)) * 7.0 * fade;
	return normalize(vec3(-slope, 1.0));
}

// The water whose own colour lit is `base`, at `at`, seen from the eye
// `towardsEye` (a unit vector), its waves' `normal` there: the sky mirrored
// by them, the more the lower the eye looks across it (Fresnel). In a map's
// fog the sky is its colour (`haze` rgb), as much as it is thick (w, 0..1):
// the water mirrors the fog, not the sky behind it. Where the mirrored
// world shows (`near` rgb, as much as w), it, not the sky.
vec3 waterSurface(vec3 base, vec3 at, vec3 towardsEye, vec3 normal, vec4 haze, vec4 near)
{
	vec3 mirrored = reflect(-towardsEye, normal);
	// A wave cannot mirror what lies below the horizon: the sky just above it.
	mirrored.z = max(abs(mirrored.z), 0.01);
	vec3 sky = mix(skyColour(normalize(mirrored), at.xy), haze.rgb, haze.w);
	sky = mix(sky, near.rgb, near.a);
	float facing = clamp(dot(normal, towardsEye), 0.0, 1.0);
	float share = 0.02 + 0.98 * pow(1.0 - facing, 5.0);
	return mix(base * 0.75, sky, share);
}

// How hard the wind blows over the water: about 0.5 under a clear sky, up
// to 1.2 under a covered one.
float waterHard()
{
	return length(u_water.zw);
}

// How much foam the waves break into on the shore: little on a calm sea.
float foamShare()
{
	return mix(0.2, 1.0, smoothstep(0.6, 1.0, waterHard()));
}

// The flashes of one grid of `cell` map units over the water at `at`
// (map units): each cell a facet of its own, tilted at random and anew
// every little while, fading in and out; it flashes as a point at a place
// of its own when its tilt turns the sun into the eye, which happens to
// `lobe` (0..1) of the facets. x: the flash, y: how much the grid is seen
// as points (1, none where a pixel, `footprint` map units, holds a cell).
vec2 glints(vec2 at, float cell, float lobe, float footprint, float seconds)
{
	float seen = 1.0 - smoothstep(0.12 * cell, 0.4 * cell, footprint);
	if (seen <= 0.0)
	{
		return vec2_splat(0.0);
	}
	vec2 c = floor(at / cell);
	const float life = 0.7; // seconds
	float phase = seconds / life + hash3(vec3(c, cell));
	float turn = floor(phase);
	float on = step(hash3(vec3(c, turn + 0.37 * cell)), lobe * 0.5);
	vec2 spot = vec2(hash3(vec3(c, turn + 11.0)), hash3(vec3(c, turn + 23.0))) * 0.6 + 0.2;
	vec2 off = at / cell - c - spot;
	float radius = max(0.08, 1.2 * footprint / cell);
	float spark = exp(-dot(off, off) / (radius * radius));
	float fade = sin(3.1415927 * fract(phase));
	return vec2(on * spark * fade * fade, seen);
}

// The sun glittering on the ripples at `at`, seen from the eye
// `towardsEye` (a unit vector), the waves' `normal` there, a pixel
// `footprint` map units across, `light` (0..1) of the sun reaching it
// (shadows, clouds, fog): bright points where the ripples' facets turn the
// sun into the eye, most of them where the waves mirror it, a path under
// it towards the eye, fewer off it; far away, where a pixel holds many,
// their mean. None with the sun down. Added to the water's colour.
vec3 sunGlitter(vec3 at, vec3 towardsEye, vec3 normal, float footprint, float light)
{
	vec3 sun = normalize(u_sun.xyz);
	float shown = light * smoothstep(0.0, 0.1, sun.z);
	if (shown <= 0.001)
	{
		return vec3_splat(0.0);
	}
	// The ripples' facets lean off the waves the more the harder the wind.
	float rough = 0.06 + 0.1 * waterHard();
	vec3 halfway = normalize(sun + towardsEye);
	float lean = 1.0 - clamp(dot(halfway, normal), 0.0, 1.0);
	float lobe = exp(-2.0 * lean / (rough * rough));
	vec2 small = glints(at.xy, 6.0, lobe, footprint, u_water.y);
	vec2 large = glints(at.xy + vec2(17.0, 5.0), 40.0, lobe, footprint, u_water.y * 0.8);
	float mean = lobe * 0.15;
	float glitter = mix(mix(mean, large.x, large.y), small.x, small.y);
	return sunColour(sun.z) * 5.0 * shown * glitter;
}
