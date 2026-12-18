// Our own water (05-rendering.md), for the sea behind the world
// (shaders/sky) and the water of the map, its wells and fountains
// (shaders/world): waves running with the wind, the sky mirrored in them
// (sky.sh, included before), more of it the lower the eye looks across.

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

// The normal of a river's water at `at` flowing `down` (a unit vector):
// ripples carried down by the current, two of them half a while apart, each
// let go and taken anew as the other is seen, so that none stretches.
vec3 riverNormal(vec2 at, float far, vec2 down)
{
	const float period = 4.0; // seconds
	const float speed = 70.0; // map units a second
	float first = fract(u_water.y / period);
	float second = fract(u_water.y / period + 0.5);
	vec3 one = wavesNormal(at - down * (speed * period * first), far, down, 0.4, 0.0);
	vec3 other = wavesNormal(at - down * (speed * period * second), far, down, 0.4, 0.0);
	return normalize(mix(other, one, 1.0 - abs(2.0 * first - 1.0)));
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
