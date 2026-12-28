// The noise and the colours of our fires (shaders/fire, shaders/plasma):
// value noise exact in floats, its sums, and the colour of a flame by its
// heat.

#ifndef MM6R_FIRE_SH
#define MM6R_FIRE_SH

// Value noise on a lattice of whole numbers below 289 mixed by a polynomial
// modulo 289, exact in floats, as the clouds' (shaders/common/clouds.sh), in 3D.
float firePermute(float x)
{
	return mod((x * 34.0 + 1.0) * x, 289.0);
}

float fireLattice(vec3 i)
{
	vec3 at = mod(i, 289.0);
	return firePermute(firePermute(firePermute(at.x) + at.y) + at.z) / 289.0;
}

float fireNoise(vec3 p)
{
	vec3 i = floor(p);
	vec3 f = p - i;
	vec3 u = f * f * (3.0 - 2.0 * f);
	float x00 = mix(fireLattice(i), fireLattice(i + vec3(1.0, 0.0, 0.0)), u.x);
	float x10 = mix(fireLattice(i + vec3(0.0, 1.0, 0.0)), fireLattice(i + vec3(1.0, 1.0, 0.0)), u.x);
	float x01 = mix(fireLattice(i + vec3(0.0, 0.0, 1.0)), fireLattice(i + vec3(1.0, 0.0, 1.0)), u.x);
	float x11 = mix(fireLattice(i + vec3(0.0, 1.0, 1.0)), fireLattice(i + vec3(1.0, 1.0, 1.0)), u.x);
	return mix(mix(x00, x10, u.y), mix(x01, x11, u.y), u.z);
}

float fireFbm2(vec3 p)
{
	return 0.5 * fireNoise(p) + 0.25 * fireNoise(p * 2.03 + 17.0);
}

float fireFbm4(vec3 p)
{
	float sum = 0.0;
	float amplitude = 0.5;
	for (int octave = 0; octave < 4; ++octave)
	{
		sum += amplitude * fireNoise(p);
		p = p * 2.03 + 17.0;
		amplitude *= 0.5;
	}
	return sum;
}

// The colour of the flame by its heat, 0 to 1: dark red, orange, yellow, near white.
vec3 fireColour(float heat)
{
	float x = clamp(heat, 0.0, 1.0) * 4.0;
	vec3 c0 = vec3(0.0, 0.0, 0.0);
	vec3 c1 = vec3(0.55, 0.06, 0.01);
	vec3 c2 = vec3(1.0, 0.35, 0.04);
	vec3 c3 = vec3(1.0, 0.72, 0.22);
	vec3 c4 = vec3(1.0, 0.95, 0.75);
	vec3 c = mix(c0, c1, clamp(x, 0.0, 1.0));
	c = mix(c, c2, clamp(x - 1.0, 0.0, 1.0));
	c = mix(c, c3, clamp(x - 2.0, 0.0, 1.0));
	return mix(c, c4, clamp(x - 3.0, 0.0, 1.0));
}

#endif
