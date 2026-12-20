// Our own water (05-rendering.md), for the sea behind the world
// (shaders/sky) and the water of the map, its wells and fountains
// (shaders/world): its surface the waves of every length the CPU works out
// each frame (render/sea_waves.h), three bands of them, each a tile of
// their slopes and, at each level of its mips, of how much those vary
// within it, all in one atlas. The sky is mirrored by the mean slope a pixel sees (sky.sh,
// included before), more of it the lower the eye looks across; the sun by
// every ripple in it, as rough as they vary there: points where single
// ripples turn it into the eye near, a broad path far off, nothing drawn;
// the foam on the shore as hard as the wind.

SAMPLER2D(s_waves, 7);
uniform vec4 u_water;  // x: 1 for water (the world's), y: seconds, zw: whither the wind blows, as long as it is hard
uniform vec4 u_waves;  // xyz: 1 over each band's tile in map units (0: no waves), w: the slope variance finer than them
uniform vec4 u_waveTurns; // xyz: each band's tile turned from the wind, radians; w: a band's height in the atlas
uniform vec4 u_eye;    // xyz: the camera; w: (the sky's) the brightness of the sea and the fog
uniform vec4 u_waterColour; // rgb: the water's own colour, its texture's mean (its pattern is not drawn)
uniform vec4 u_splashes[8]; // xy: the middle of a fountain's falling water, z: how far round it it meets the pool
                            // (0: none), w: the pool's height

// The atlas (render/sea_waves.h): a band's tile of 128 cells, 8 levels.
#define WAVE_CELLS 128.0
#define WAVE_LEVELS 8.0
#define WAVE_ATLAS_WIDTH 196.0

// Whither the wind blows over the water (a unit vector).
vec2 windWay()
{
	float hard = length(u_water.zw);
	return hard > 0.001 ? u_water.zw / hard : vec2(1.0, 0.0);
}

// The moments of band `band`'s slopes at level `level` (a whole number) at
// `cell` (level 0 cells of its tile, any number: the tile repeats), smoothed
// between the cells: x, y the mean, z, w the mean squares, in the tile's
// frame.
vec4 waveLevel(float band, float level, vec2 cell)
{
	float side = WAVE_CELLS / exp2(level);
	vec2 origin = level < 0.5 ? vec2(0.0, 0.0)
	                          : vec2(WAVE_CELLS + 2.0, WAVE_CELLS - 2.0 * side + 2.0 * (level - 1.0));
	origin.y += band * u_waveTurns.w;
	vec2 within = fract(cell / WAVE_CELLS) * side;
	vec2 at = (origin + 1.0 + within) / vec2(WAVE_ATLAS_WIDTH, 3.0 * u_waveTurns.w);
	return texture2DLod(s_waves, at, 0.0);
}

// The moments of band `band`'s slopes over a pixel at `cell` (as
// waveLevel) `size` level 0 cells across: between the two levels nearest
// that size; the last level alone where the pixel holds a whole tile.
vec4 waveBand(float band, vec2 cell, float size)
{
	float lod = clamp(log2(max(size, 0.0001)), 0.0, WAVE_LEVELS - 1.0);
	float low = floor(lod);
	if (low >= WAVE_LEVELS - 1.0)
	{
		return waveLevel(band, low, cell);
	}
	return mix(waveLevel(band, low, cell), waveLevel(band, low + 1.0, cell), lod - low);
}

// Band `band`'s waves over a pixel at `at` (in the wind's frame, map units)
// `size` map units across, its tile `scale` (1 over it) turned `turn` from the
// wind, its slopes `strength` times as steep: x, y the mean slope in the
// wind's frame; z, w how much they vary along the wind and across it.
vec4 waveBandSeen(float band, vec2 at, float size, float scale, float turn, float strength)
{
	float c = cos(turn);
	float s = sin(turn);
	vec2 inTile = vec2(c * at.x + s * at.y, -s * at.x + c * at.y) * (scale * WAVE_CELLS);
	vec4 m = waveBand(band, inTile, size * scale * WAVE_CELLS);
	vec2 mean = m.xy * strength;
	vec2 spread = max(m.zw - m.xy * m.xy, vec2_splat(0.0)) * (strength * strength);
	// Back to the wind's frame: the mean turned, the spread along its axes.
	return vec4(c * mean.x - s * mean.y, s * mean.x + c * mean.y, c * c * spread.x + s * s * spread.y,
	            s * s * spread.x + c * c * spread.y);
}

// The waves a pixel sees at `at` (map units), its sides `dx` and `dy` on the
// water, in a river flowing `down` (a unit vector) as much as `river` (0..1):
// xy the mean slope there in the world's frame, z and w how much the slopes
// vary within it along the wind and across it. The ripples are steeper where
// a gust blows harder (slow patches of the wind), as on a real sea. A
// river's current carries its ripples at some 70 units a second, two layers
// of them half a while apart, each let go and taken anew as the other is
// seen, so that none stretches; the long waves of the wind do not reach it.
vec4 seaWaves(vec2 at, vec2 dx, vec2 dy, vec2 down, float river)
{
	if (u_waves.x <= 0.0)
	{
		return vec4(0.0, 0.0, 0.0001, 0.0001);
	}
	vec2 wind = windWay();
	vec2 side = vec2(-wind.y, wind.x);
	vec2 p = vec2(dot(at, wind), dot(at, side));
	// A pixel's size: between the mean of its sides and its longer side, so
	// that the water a slanting pixel holds is neither lost nor smeared.
	float shorter = min(length(dx), length(dy));
	float longer = max(length(dx), length(dy));
	float size = max(sqrt(shorter * longer), 0.25 * longer);
	vec2 drift = vec2(u_water.y * 0.02, u_water.y * -0.013);
	float gust = 0.55 + 0.9 * (0.65 * noise(at / 2600.0 + drift) + 0.35 * noise(at / 900.0 - drift * 1.7));
	vec4 waves = waveBandSeen(0.0, p, size, u_waves.x, u_waveTurns.x, 1.0) * (1.0 - river);
	waves.zw *= 1.0 - river;
	if (river > 0.01)
	{
		const float period = 2.0; // seconds
		const float speed = 70.0; // map units a second
		float first = fract(u_water.y / period);
		float second = fract(u_water.y / period + 0.5);
		vec2 flow = vec2(dot(down, wind), dot(down, side)) * (speed * period);
		float share = 1.0 - abs(2.0 * first - 1.0);
		vec2 one = p - flow * first;
		vec2 other = p - flow * second;
		vec4 still = waveBandSeen(1.0, p, size, u_waves.y, u_waveTurns.y, gust) +
		             waveBandSeen(2.0, p, size, u_waves.z, u_waveTurns.z, gust);
		vec4 flowing = mix(waveBandSeen(1.0, other, size, u_waves.y, u_waveTurns.y, gust) +
		                       waveBandSeen(2.0, other, size, u_waves.z, u_waveTurns.z, gust),
		                   waveBandSeen(1.0, one, size, u_waves.y, u_waveTurns.y, gust) +
		                       waveBandSeen(2.0, one, size, u_waves.z, u_waveTurns.z, gust),
		                   share);
		waves += mix(still, flowing, river);
	}
	else
	{
		waves += waveBandSeen(1.0, p, size, u_waves.y, u_waveTurns.y, gust);
		waves += waveBandSeen(2.0, p, size, u_waves.z, u_waveTurns.z, gust);
	}
	waves.zw += vec2_splat(0.5 * u_waves.w * gust * gust);
	return vec4(wind * waves.x + side * waves.y, waves.zw);
}

// The normal of the water whose waves are `waves` (seaWaves).
vec3 wavesNormal(vec4 waves)
{
	return normalize(vec3(-waves.xy, 1.0));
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

// The sun mirrored by the ripples a pixel sees, from the eye `towardsEye`
// (a unit vector), its `waves` (seaWaves), `light` (0..1) of the sun
// reaching it (shadows, clouds, fog): as much as the share of the ripples
// there turned to mirror the sun into the eye (their slopes spread about the
// mean as a Gaussian, Beckmann's microfacets; Fresnel). Near, where a pixel
// holds a ripple or two, single points; far, a path under the sun towards
// the eye. None with the sun down. Added to the water's colour.
vec3 sunOnWater(vec3 towardsEye, vec4 waves, float light)
{
	vec3 sun = normalize(u_sun.xyz);
	float shown = light * smoothstep(0.0, 0.1, sun.z);
	vec3 halfway = normalize(sun + towardsEye);
	if (shown <= 0.001 || halfway.z <= 0.01)
	{
		return vec3_splat(0.0);
	}
	// The slope a ripple needs to turn the sun into the eye, off the mean.
	vec2 off = -halfway.xy / halfway.z - waves.xy;
	vec2 wind = windWay();
	vec2 along = vec2(dot(off, wind), dot(off, vec2(-wind.y, wind.x)));
	// The sun's disc is not a point.
	vec2 spread = waves.zw + vec2_splat(0.0001);
	float share = exp(-0.5 * (along.x * along.x / spread.x + along.y * along.y / spread.y)) /
	              (6.2831853 * sqrt(spread.x * spread.y));
	float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(dot(halfway, towardsEye), 0.0, 1.0), 5.0);
	float h2 = halfway.z * halfway.z;
	float mirrored = min(fresnel * share / (4.0 * max(towardsEye.z, 0.05) * h2 * h2), 40.0);
	const float brightness = 8.0; // the sun's light against the sky's
	return sunColour(sun.z) * brightness * shown * mirrored;
}

// Where a fountain's water falls into its pool (u_splashes) at `at`: rings
// of ripples running out from the line it falls along, both ways, fading as
// they go, and foam broken along that line. xy: the slope they add, z: the
// foam.
vec3 splashes(vec3 at)
{
	vec3 sum = vec3_splat(0.0);
	for (int i = 0; i < 8; ++i)
	{
		vec4 splash = u_splashes[i];
		if (splash.z > 0.0 && abs(at.z - splash.w) < 8.0)
		{
			vec2 off = at.xy - splash.xy;
			float d = length(off);
			float ring = d - splash.z;
			float away = abs(ring);
			if (away < 200.0)
			{
				const float k = 0.52;     // ripples some 12 units long
				const float speed = 23.0; // map units a second
				vec2 way = (d > 0.001 ? off / d : vec2(1.0, 0.0)) * (ring < 0.0 ? -1.0 : 1.0);
				float fade = exp(-away / 50.0);
				sum.xy += way * (0.25 * fade * cos(k * (away - speed * u_water.y)));
				float broken = 0.55 + 0.45 * noise(at.xy / 6.0 + vec2(u_water.y * 3.0, u_water.y * -2.0));
				sum.z = max(sum.z, (1.0 - smoothstep(3.0, 18.0, away)) * broken);
			}
		}
	}
	return sum;
}

// A fountain's falling water drawn as water (water_sprites.h): the pixel
// painted `painted` in the original's picture, the sprite lit `lit`, at
// `at`: its surface faces the eye, bent by ripples running down it; it
// mirrors the sky the more the more it turns away (Fresnel), glints where it
// turns the sun into the eye, and between is water full of air, white where
// the picture is light, the water's own colour where it is dark.
vec3 fallingWater(vec3 painted, vec3 lit, vec3 at)
{
	vec3 towardsEye = normalize(u_eye.xyz - at);
	vec3 across = vec3(-towardsEye.y, towardsEye.x, 0.0);
	across = dot(across, across) > 0.000001 ? normalize(across) : vec3(1.0, 0.0, 0.0);
	vec2 p = vec2(dot(at.xy, across.xy) / 5.0, at.z / 9.0 + u_water.y * 4.0);
	float bendAcross = noise(p) - 0.5;
	float bendUp = noise(p * 1.7 + vec2(3.1, 7.7)) - 0.5;
	vec3 normal = normalize(towardsEye + across * (bendAcross * 1.6) + vec3(0.0, 0.0, bendUp * 0.8));
	vec3 mirrored = reflect(-towardsEye, normal);
	mirrored.z = abs(mirrored.z) + 0.02;
	vec3 sky = skyColour(normalize(mirrored), at.xy);
	float facing = clamp(dot(normal, towardsEye), 0.0, 1.0);
	float fresnel = 0.02 + 0.98 * pow(1.0 - facing, 5.0);
	float light = dot(painted, vec3(0.3, 0.59, 0.11));
	vec3 body = mix(u_waterColour.rgb * 1.2, vec3(0.9, 0.95, 1.0), smoothstep(0.25, 0.8, light)) * lit;
	vec3 colour = mix(body, sky, clamp(0.3 + fresnel, 0.0, 1.0));
	vec3 sun = normalize(u_sun.xyz);
	float glint = pow(clamp(dot(reflect(-sun, normal), towardsEye), 0.0, 1.0), 120.0) * smoothstep(0.0, 0.1, sun.z);
	return colour + sunColour(sun.z) * (3.0 * glint);
}
