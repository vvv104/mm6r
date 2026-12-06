$input v_texcoord0, v_texcoord1

// A watch glass over a round face (render::Canvas::dome): a dome whose side
// stands upright at its edge and rounds over smoothly into a flat top (its
// height (1 - r^k)^(1/k)). Clear glass shows what lies under it and
// reflects a soft studio light from the top left, the more the more it
// turns away from the viewer (Fresnel, Schlick): little over the flat top, a
// streak where its shoulder turns to the light, and a thin bright line all
// round its upright edge. Drawn with premultiplied alpha: the reflection
// over what is under it.

#include <bgfx_shader.sh>

uniform vec4 u_domeShape; // x: a pixel, a share of the radius; y: the height over the radius; z: k

vec3 studio(vec3 d)
{
	vec3 key = normalize(vec3(-0.45, -0.6, 0.66));
	vec3 rim = normalize(vec3(0.55, 0.3, 0.78));
	float light = 0.25 + 0.45 * max(d.z, 0.0) + 3.0 * pow(max(dot(d, key), 0.0), 24.0)
	            + 1.2 * pow(max(dot(d, rim), 0.0), 40.0);
	return vec3_splat(light);
}

void main()
{
	vec2 p = v_texcoord0 * 2.0 - 1.0;
	float r = length(p);
	float cover = clamp((1.0 - r) / u_domeShape.x, 0.0, 1.0);
	if (cover <= 0.0)
	{
		discard;
	}
	// The slope of the height along the radius; the normal leans out by it.
	float k = u_domeShape.z;
	float rc = min(r, 1.0 - 0.25 * u_domeShape.x);
	float slope = u_domeShape.y * pow(rc, k - 1.0) * pow(1.0 - pow(rc, k), 1.0 / k - 1.0);
	vec2 out_ = r > 0.0 ? p / r : vec2_splat(0.0);
	vec3 normal = normalize(vec3(out_ * slope, 1.0));
	vec3 view = vec3(0.0, 0.0, -1.0);
	float r0 = (1.0 - 1.5) / (1.0 + 1.5);
	r0 *= r0;
	float reflected = r0 + (1.0 - r0) * pow(1.0 - normal.z, 5.0);
	vec3 mirrored = reflect(view, normal);
	vec3 light = studio(mirrored) * reflected;
	// The key light's streak: a bright source mirrored in the glass.
	light += vec3_splat(0.9 * pow(max(dot(mirrored, normalize(vec3(-0.45, -0.6, 0.66))), 0.0), 60.0));
	gl_FragColor = vec4(min(light, vec3_splat(1.0)) * cover, reflected * cover);
}
