// Our own sky (05-rendering.md), for the sky that draws it (shaders/sky)
// and the water that mirrors it (shaders/world): the air coloured by the
// sun's height, the sun, the moon in its phase, the stars and the clouds
// (clouds.sh, included before).

uniform vec4 u_sun;         // xyz: towards the sun
uniform vec4 u_moon;        // xyz: towards the moon, w: the share of its face lit
uniform vec4 u_moonLight;   // xyz: whence the sun lights the moon
uniform vec4 u_stars[3];    // xyz: where east, north and up lie among the stars

float hash3(vec3 p)
{
	p = fract(p * 0.3183099 + vec3(0.1, 0.2, 0.3));
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

vec3 sunColour(float height)
{
	return mix(vec3(1.0, 0.42, 0.18), vec3(1.0, 0.96, 0.9), smoothstep(0.0, 0.35, height));
}

// The air seen along `ray` (no clouds, no sun disc).
vec3 air(vec3 ray, vec3 sun, float moonlight)
{
	float day = smoothstep(-0.12, 0.2, sun.z);
	float low = pow(1.0 - max(ray.z, 0.0), 3.0);
	vec3 zenith = mix(vec3(0.008, 0.012, 0.035), vec3(0.18, 0.38, 0.78), day);
	vec3 horizon = mix(vec3(0.025, 0.035, 0.07), vec3(0.62, 0.76, 0.92), day);
	vec3 colour = mix(zenith, horizon, low);
	// The sunset: red towards the sun, low in the sky.
	float dusk = (1.0 - smoothstep(0.0, 0.3, sun.z)) * smoothstep(-0.2, 0.0, sun.z);
	float towards = 0.5 + 0.5 * dot(normalize(ray.xy + vec2(0.0001, 0.0)), normalize(sun.xy + vec2(0.0001, 0.0)));
	colour = mix(colour, vec3(0.95, 0.45, 0.22), dusk * low * towards * towards);
	// The moon lights the night sky a little.
	colour += vec3(0.02, 0.03, 0.06) * moonlight * (1.0 - day);
	// The glow round the sun, by the distance from it: exp(-k (1 - cos))
	// rather than a high power of the cosine, whose log near 1 some GPUs
	// take coarsely and drew rings.
	float off = 1.0 - clamp(dot(ray, sun), -1.0, 1.0);
	colour += sunColour(sun.z) * (exp(-48.0 * off) * 0.5 + exp(-6.0 * off) * 0.12) * smoothstep(-0.1, 0.05, sun.z);
	return colour;
}

// The sky seen along `ray` from above `origin` (map units): what lies
// behind the world, and what the water mirrors.
vec3 skyColour(vec3 ray, vec2 origin)
{
	vec3 sun = normalize(u_sun.xyz);
	vec3 moon = normalize(u_moon.xyz);
	float moonUp = smoothstep(-0.05, 0.05, moon.z);
	float moonlight = u_moon.w * moonUp;
	vec3 colour = air(ray, sun, moonlight);
	float day = smoothstep(-0.12, 0.2, sun.z);

	// The stars, fixed to the sky's directions: in some cells of a grid
	// round the eye a point at a place of its own, a pixel or so across
	// whatever the screen, of a brightness of its own.
	// The size of a pixel is taken outside the branch: derivatives inside
	// it are undefined and drew the stars as hollow shapes. The point keeps
	// clear of its cell's sides, so that no side cuts it.
	// They turn with the sky round its pole (rules::toStars).
	vec3 starlight = vec3_splat(0.0);
	const float cells = 140.0;
	vec3 among = ray.x * u_stars[0].xyz + ray.y * u_stars[1].xyz + ray.z * u_stars[2].xyz;
	float pixel = max(length(fwidth(among)), 1.0e-5);
	vec3 cell = floor(among * cells);
	float star = hash3(cell);
	if (star > 0.992)
	{
		vec3 inside = vec3(hash3(cell + 1.3), hash3(cell + 2.7), hash3(cell + 4.1));
		vec3 place = normalize(cell + 0.35 + 0.3 * inside);
		// On the sphere the point may fall near a side or out of the cell.
		vec3 within = place * cells - cell;
		float clear = step(0.25, min(within.x, min(within.y, within.z))) *
		              step(max(within.x, max(within.y, within.z)), 0.75);
		float away = length(among - place) / pixel;
		float shine = exp(-away * away * 0.45);
		float magnitude = pow(hash3(cell + 7.7), 3.0);
		float twinkle = 0.75 + 0.25 * sin(u_clouds.z * 3.0 + star * 5000.0);
		starlight = vec3(0.85, 0.9, 1.0) * clear * shine * (1.0 + 2.5 * magnitude) * twinkle * (1.0 - day) *
		            smoothstep(0.0, 0.15, ray.z);
	}

	// The moon: a lit sphere, its phase growing smoothly with the days, its
	// dark seas and bright highlands, its dark side faintly seen at night.
	// Its rim smoothed over about a pixel (the size taken outside the branch,
	// as the stars').
	const float moonRadius = 0.03;
	vec3 right = normalize(cross(moon, vec3(0.0, 0.0, 1.0)) + vec3(0.0001, 0.0, 0.0));
	vec3 up = cross(right, moon);
	vec2 q = vec2(dot(ray, right), dot(ray, up)) / moonRadius;
	float r = length(q);
	float rim = max(fwidth(r), 1.0e-4);
	float behindMoon = 0.0;
	if (dot(ray, moon) > 0.0 && r < 1.0)
	{
		vec3 normal = q.x * right + q.y * up - sqrt(max(1.0 - r * r, 0.0)) * moon;
		float towards = dot(normal, normalize(u_moonLight.xyz));
		// Round, not a flat cut disc: the light falls off towards the line
		// of the shadow, which its mountains and craters make ragged, and
		// its rim is a little darker than its middle.
		float rough = towards + 0.12 * (fbm(q * 5.0 + vec2(17.0, 2.0)) - 0.5);
		float lit = smoothstep(-0.03, 0.08, rough) * mix(0.25, 1.0, pow(clamp(rough, 0.0, 1.0), 0.6));
		lit *= mix(0.75, 1.0, sqrt(max(1.0 - r * r, 0.0)));
		float seas = smoothstep(0.42, 0.62, fbm(q * 1.4 + vec2(3.0, 7.0)));
		float albedo = mix(1.0, 0.58, seas) * (0.9 + 0.1 * fbm(q * 7.0 + vec2(11.0, 5.0)));
		float edge = 1.0 - smoothstep(1.0 - 1.5 * rim, 1.0, r);
		vec3 white = vec3(0.96, 0.95, 0.9) * albedo;
		// At night it shines on the dark; by day its lit part stands over the
		// blue as a pale disc, its dark part lost in the air.
		vec3 night = colour + white * (lit + 0.03);
		vec3 byDay = mix(colour, mix(colour, white, 0.85), lit);
		colour = mix(colour, mix(night, byDay, day), edge * moonUp);
		behindMoon = edge * moonUp;
	}
	// The stars where the moon does not hide them.
	colour += starlight * (1.0 - behindMoon);

	// The sun's disc.
	float disc = smoothstep(0.99965, 0.9998, dot(ray, sun));
	colour = mix(colour, sunColour(sun.z) * 6.0, disc * smoothstep(-0.03, 0.02, sun.z));

	// The clouds on their plane, fading into the air far away.
	vec2 at = origin + ray.xy * (u_skyPlane.x / max(ray.z, 0.02));
	float far = smoothstep(0.02, 0.18, ray.z);
	float density = cloudDensity(at) * far;
	if (density > 0.001)
	{
		// Lit from the side of the light: thinner towards it.
		vec3 light = sun.z > -0.05 ? sun : moon;
		vec2 towardsLight = normalize(light.xy + vec2(0.0001, 0.0)) * 1500.0;
		float shade = cloudDensity(at + towardsLight);
		float lit = 1.0 - 0.55 * shade;
		vec3 dayColour = sunColour(sun.z) * mix(0.55, 1.0, lit) * mix(1.0, 0.62, u_clouds.x * u_clouds.x);
		vec3 nightColour = vec3(0.05, 0.06, 0.09) * (0.3 + moonlight * lit);
		vec3 cloud = mix(nightColour, dayColour, day);
		// The silver lining towards the sun.
		cloud += sunColour(sun.z) * exp(-12.0 * (1.0 - clamp(dot(ray, sun), -1.0, 1.0))) * (1.0 - density) * 0.6 * day;
		// The light of the sky under them.
		cloud += air(vec3(0.0, 0.0, 1.0), sun, moonlight) * 0.25;
		colour = mix(colour, cloud, density);
	}
	// Far away, where the clouds fade, an overcast sky is grey to the horizon.
	float grey = smoothstep(0.7, 1.0, u_clouds.x);
	vec3 overcast = mix(vec3(0.03, 0.035, 0.05), vec3(0.55, 0.57, 0.6) * sunColour(sun.z), day);
	colour = mix(colour, overcast, grey * (1.0 - far));
	return colour;
}
