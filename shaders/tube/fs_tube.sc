$input v_texcoord0, v_texcoord1

// A round glass tube with tinted water in it (render::Canvas::tube). The
// surface map gives each pixel the x and y of the tube's normal there (rg,
// 0.5 facing the viewer) and the share of the pixel the tube covers (a). The
// glass reflects a soft studio light from the top left, more where it turns
// away (Fresnel, Schlick); what lies behind shows through, bent by the round
// tube as by a lens. Below the water's level the light also goes through
// water tinted the liquid's colour and glowing it, deeper where the way
// through is longer (the middle), with a light line at the surface.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0); // the surface map
SAMPLER2D(s_scene, 1);   // the world under the interface
uniform vec4 u_tubePlace;  // xy: 1 / the frame's size
uniform vec4 u_tubeLiquid; // rgb: the light the water lets through across the tube; a: its level (from the top)
uniform vec4 u_tubeShape;  // x: a pixel, a share of the rectangle's height; zw: the tube's thickness, a share
                           // of the frame
uniform vec4 u_tubeGlow;   // rgb: the light the water gives itself across the tube's middle

vec3 studio(vec3 d)
{
	vec3 key = normalize(vec3(-0.45, -0.6, 0.66));
	vec3 rim = normalize(vec3(0.55, 0.3, 0.78));
	float light = 0.18 + 0.55 * max(d.z, 0.0) + 3.0 * pow(max(dot(d, key), 0.0), 24.0)
	            + 1.2 * pow(max(dot(d, rim), 0.0), 40.0);
	return vec3_splat(light);
}

void main()
{
	vec4 surface = texture2D(s_texture, v_texcoord0);
	if (surface.a < 0.004)
	{
		discard;
	}
	vec2 slope = surface.xy * 2.0 - 1.0;
	vec3 normal = vec3(slope, sqrt(max(0.0, 1.0 - dot(slope, slope))));
	vec3 view = vec3(0.0, 0.0, -1.0);
	float r0 = (1.0 - 1.5) / (1.0 + 1.5);
	r0 *= r0;
	float reflected = r0 + (1.0 - r0) * pow(1.0 - normal.z, 5.0);

	// Through the tube: what lies behind, bent as by a lens; the glass a
	// little darker where the way through it is longer.
	vec3 behind = texture2D(s_scene, v_texcoord1 - slope * 0.5 * u_tubeShape.zw).rgb;
	vec3 through = behind * mix(0.8, 1.0, normal.z);
	float level = u_tubeLiquid.a;
	if (v_texcoord0.y >= level)
	{
		vec3 water = u_tubeLiquid.rgb;
		through = through * pow(water, vec3_splat(normal.z)) + u_tubeGlow.rgb * (0.4 + 0.6 * normal.z);
		// The water's surface.
		float surfaceLine = 1.0 - clamp((v_texcoord0.y - level) / (1.5 * u_tubeShape.x), 0.0, 1.0);
		through += surfaceLine * 0.35 * mix(water, vec3_splat(1.0), 0.5);
	}
	vec3 mirrored = reflect(view, normal);
	vec3 colour = through * (1.0 - reflected) + reflected * studio(mirrored);
	// The key light's streak along the tube: a bright source mirrored in the glass.
	float streak = pow(max(dot(mirrored, normalize(vec3(-0.45, -0.6, 0.66))), 0.0), 60.0);
	colour += vec3_splat(0.9 * streak);
	gl_FragColor = vec4(min(colour, vec3_splat(1.0)), surface.a);
}
