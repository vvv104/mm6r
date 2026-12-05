$input v_texcoord0, v_texcoord1

// A cut stone (render::Canvas::gem), traced ray by ray: reflected off the
// face it meets and bent into it, then from face to face inside, losing light
// by the way (Beer-Lambert) and partly leaving at each face (Fresnel, Schlick;
// held in past the critical angle). What leaves upwards sees a soft light from
// the top left; what leaves downwards, the world under the stone. Four rays a
// pixel; the stone covers as much of it as of them meet it. The stone glows a
// little of itself, more where it is thicker.

#include <bgfx_shader.sh>

#define MAX_FACES 32
#define BOUNCES 8

SAMPLER2D(s_scene, 0);           // the world under the interface
uniform vec4 u_gemPlace;         // xy: 1 / the frame's size; zw: the stone's size / the frame's
uniform vec4 u_gemShape;         // xy: the units across the stone's rectangle; z: the face count; w: units a pixel
uniform vec4 u_gemMaterial;      // rgb: the light a unit takes; a: the refractive index
uniform vec4 u_gemGlow;          // rgb: the light the stone gives of itself where it is w thick
uniform vec4 u_gemFaces[MAX_FACES]; // xyz: outward normal (x right, y down, z to the viewer); w: offset

// The light coming along -d from above: a soft studio, a key light at the
// top left and a smaller one at the right.
vec3 studio(vec3 d)
{
	vec3 key = normalize(vec3(-0.45, -0.6, 0.66));
	vec3 rim = normalize(vec3(0.55, 0.3, 0.78));
	float light = 0.18 + 0.55 * max(d.z, 0.0) + 3.0 * pow(max(dot(d, key), 0.0), 24.0)
	            + 1.2 * pow(max(dot(d, rim), 0.0), 40.0);
	return vec3_splat(light);
}

// The light coming along -d at the place `at` of the world's picture.
vec3 around(vec3 d, vec2 at)
{
	if (d.z < 0.0)
	{
		return texture2D(s_scene, at + d.xy * 0.15 * u_gemPlace.zw).rgb * 0.9;
	}
	return studio(d);
}

float fresnel(float cosine, float from, float to)
{
	float r0 = (from - to) / (from + to);
	r0 *= r0;
	return r0 + (1.0 - r0) * pow(1.0 - cosine, 5.0);
}

// The light a ray through `spot` (in the stone's units) brings, and whether
// it meets the stone.
vec4 trace(vec2 spot, vec2 at)
{
	float n = u_gemMaterial.a;
	vec3 o = vec3(spot, 100.0);
	vec3 d = vec3(0.0, 0.0, -1.0); // straight at the stone: its halves alike
	float tIn = -1.0e9;
	float tOut = 1.0e9;
	vec3 normal = vec3(0.0, 0.0, 1.0);
	for (int i = 0; i < MAX_FACES; ++i)
	{
		if (float(i) >= u_gemShape.z)
		{
			break;
		}
		vec4 face = u_gemFaces[i];
		float across = dot(face.xyz, d);
		float ahead = face.w - dot(face.xyz, o);
		if (abs(across) < 1.0e-6)
		{
			// Along the face (the girdle): outside it, the ray misses the stone.
			if (ahead < 0.0)
			{
				tIn = 1.0e9;
			}
			continue;
		}
		float t = ahead / across;
		if (across < 0.0 && t > tIn)
		{
			tIn = t;
			normal = face.xyz;
		}
		else if (across > 0.0)
		{
			tOut = min(tOut, t);
		}
	}
	if (tIn >= tOut)
	{
		return vec4_splat(0.0);
	}
	vec3 p = o + d * tIn;
	float r = fresnel(clamp(-dot(d, normal), 0.0, 1.0), 1.0, n);
	vec3 light = r * around(reflect(d, normal), at);
	// Into the stone.
	float cosIn = -dot(d, normal);
	float eta = 1.0 / n;
	d = normalize(eta * d + (eta * cosIn - sqrt(max(0.0, 1.0 - eta * eta * (1.0 - cosIn * cosIn)))) * normal);
	vec3 left = vec3_splat(1.0 - r);
	for (int bounce = 0; bounce < BOUNCES; ++bounce)
	{
		float nearest = 1.0e9;
		vec3 wall = vec3(0.0, 0.0, 1.0);
		for (int i = 0; i < MAX_FACES; ++i)
		{
			if (float(i) >= u_gemShape.z)
			{
				break;
			}
			vec4 face = u_gemFaces[i];
			float across = dot(face.xyz, d);
			if (across > 1.0e-5)
			{
				float t = (face.w - dot(face.xyz, p)) / across;
				if (t < nearest)
				{
					nearest = t;
					wall = face.xyz;
				}
			}
		}
		if (nearest >= 1.0e9)
		{
			break;
		}
		nearest = max(nearest, 0.0);
		if (bounce == 0)
		{
			// Its own glow, more the thicker it is where the ray goes through.
			float depth = 1.0 - exp(-nearest / u_gemGlow.w);
			light += (1.0 - r) * u_gemGlow.rgb * min(depth / (1.0 - exp(-1.0)), 1.5);
		}
		left *= exp(-u_gemMaterial.rgb * nearest);
		p += d * nearest;
		// Out through the face, or back in past the critical angle.
		float cosine = clamp(dot(d, wall), 0.0, 1.0);
		float k = 1.0 - n * n * (1.0 - cosine * cosine);
		float back = 1.0;
		if (k > 0.0)
		{
			back = fresnel(cosine, n, 1.0);
			vec3 leaving = normalize(n * d + (n * -cosine + sqrt(k)) * -wall);
			light += left * (1.0 - back) * around(leaving, at);
		}
		left *= back;
		d = reflect(d, wall);
	}
	return vec4(light, 1.0);
}

void main()
{
	vec2 spot = (v_texcoord0 - 0.5) * u_gemShape.xy;
	float unit = u_gemShape.w;
	vec3 light = vec3_splat(0.0);
	float met = 0.0;
	for (int s = 0; s < 4; ++s)
	{
		vec2 shift = vec2(float(s - (s / 2) * 2) - 0.5, float(s / 2) - 0.5) * 0.5 * unit;
		vec4 ray = trace(spot + shift, v_texcoord1);
		light += ray.rgb;
		met += ray.a;
	}
	if (met < 0.01)
	{
		discard;
	}
	light /= met;
	// Bright light rolls off instead of clipping.
	vec3 colour = vec3_splat(1.0) - exp(-light * 1.4);
	gl_FragColor = vec4(colour, met / 4.0);
}
