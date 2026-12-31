$input v_world

// A puff of the smoke a fireball leaves behind it (render::FireEffects::
// drawSmoke, 05-rendering.md, the user's wish): a soft, billowing ball,
// lit by the fire while it is young, then grey, thinning as it swells and
// rises, gone at the end of its life. Worked out for the ray from the eye
// through this pixel: how near it passes the puff's middle, in units of its
// radius, with the billows of a noise turning slowly. Out: the light
// (premultiplied) and how much it covers.

#include <bgfx_shader.sh>

uniform vec4 u_puffAt;   // xyz: the puff's middle, w: its radius (map units)
uniform vec4 u_puffLook; // x: its age, 0..1 of its life, y: its seed, z: seconds (its own), w: the share it burns
uniform vec4 u_puffEye;  // xyz: the eye

#include "fire.sh"

void main()
{
	vec3 dir = normalize(v_world - u_puffEye.xyz);
	vec3 from = (u_puffEye.xyz - u_puffAt.xyz) / u_puffAt.w;
	vec3 nearest = from - dir * dot(from, dir);
	float r = length(nearest);
	if (r >= 1.0)
	{
		discard;
	}
	float age = u_puffLook.x;
	float seed = u_puffLook.y;
	vec3 p = nearest * 1.7 + vec3(seed * 17.0, seed * 31.0, seed * 7.0 - u_puffLook.z * 0.35);
	float billow = fireFbm4(p);
	float body = smoothstep(1.0, 0.2, r + (0.5 - billow) * 0.7);
	float covers = body * pow(1.0 - age, 1.4) * 0.6;
	if (covers < 0.004)
	{
		discard;
	}
	// Burning for the share of its life u_puffLook.w (a third behind a
	// fireball, longer behind a burning rock), cooling as it goes.
	float burning = max(1.0 - age / u_puffLook.w, 0.0);
	vec3 grey = vec3(0.21, 0.2, 0.19) * (0.7 + 0.6 * billow);
	vec3 glow = fireColour(clamp(0.7 - 0.5 * age / u_puffLook.w, 0.0, 1.0)) * burning;
	gl_FragColor = vec4((grey + glow) * covers, covers);
}
