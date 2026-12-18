// The clouds of our own sky (05-rendering.md), for the sky that draws them
// (shaders/sky) and the world they shade (shaders/world): on an endless
// plane u_skyPlane.x above the camera, worked out from noise.

uniform vec4 u_skyPlane; // x: the clouds' height above the camera, y: noise cells a map unit, zw: their drift in cells
uniform vec4 u_clouds;   // x: cover 0..1, y: size 0 small .. 1 large, z: seconds (the sky's) or how wet the ground is (the world's), w: the clouds' own seconds

// The clouds' noise lies on a lattice of whole numbers kept below 289 and
// mixed by a polynomial modulo 289, all of it exact in floats: a lattice
// point has one value whichever cell asks for it, so no cell's side shows as
// an edge, and the noise repeats every 289 cells.
float permute(float x)
{
	return mod((x * 34.0 + 1.0) * x, 289.0);
}

float lattice(vec2 i)
{
	vec2 at = mod(i, 289.0);
	return permute(permute(at.x) + at.y) / 289.0;
}

float noise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = p - i;
	vec2 u = f * f * (3.0 - 2.0 * f);
	float a = lattice(i);
	float b = lattice(i + vec2(1.0, 0.0));
	float c = lattice(i + vec2(0.0, 1.0));
	float d = lattice(i + vec2(1.0, 1.0));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Each octave turned and grown by a matrix of whole numbers, so that the sum
// repeats every 289 cells as each octave does.
float fbm(vec2 p)
{
	float sum = 0.0;
	float amplitude = 0.5;
	for (int i = 0; i < 5; ++i)
	{
		sum += amplitude * noise(p);
		p = vec2(p.x * 2.0 - p.y, p.x + p.y * 2.0);
		amplitude *= 0.5;
	}
	return sum / 0.96875;
}

// How thick the clouds are at a point of their plane (map units).
float cloudDensity(vec2 at)
{
	vec2 p = at * u_skyPlane.y + u_skyPlane.zw;
	// The clouds change their shape slowly as they drift.
	float d = fbm(p + vec2(0.0, u_clouds.w * 0.002));
	d = 0.75 * d + 0.25 * fbm(p * 3.0 - vec2(u_clouds.w * 0.004, 0.0));
	float threshold = mix(0.78, 0.08, u_clouds.x);
	return smoothstep(threshold, threshold + mix(0.12, 0.3, u_clouds.y), d);
}
