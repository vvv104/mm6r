$input v_texcoord0, v_texcoord1

// Glossy black paint on a flat cut-out of sheet metal (render::Canvas::lacquer):
// the map is the piece's cover pointing up (a: the share of a pixel it
// covers), turned round the rectangle's middle; the lights stay where they
// are. The paint is near black; as glossy paint it mirrors by Fresnel a studio
// seen from an eye above the rectangle's middle, so the flat face shines more
// towards the soft light at the top left. Under it, its soft shadow on what
// lies below. Premultiplied alpha.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0); // the cover
uniform vec4 u_lacquerPose;  // xy: cos and sin of the turn (clockwise, y down); zw: the shadow's offset in the rectangle
uniform vec4 u_lacquerShape; // x: the shadow's softness in the rectangle; y: how dark it is

// Where in the map the point `p` of the rectangle (0..1) is, the map turned.
vec2 inMap(vec2 p)
{
	vec2 d = p - 0.5;
	float c = u_lacquerPose.x;
	float s = u_lacquerPose.y;
	return vec2(c * d.x + s * d.y, -s * d.x + c * d.y) + 0.5;
}

float coverAt(vec2 p)
{
	vec2 m = inMap(p);
	if (m.x < 0.0 || m.y < 0.0 || m.x > 1.0 || m.y > 1.0)
	{
		return 0.0;
	}
	return texture2DLod(s_texture, m, 0.0).a;
}

void main()
{
	vec2 m = inMap(v_texcoord0);
	float cover = texture2DLod(s_texture, m, 0.0).a;
	if (m.x < 0.0 || m.y < 0.0 || m.x > 1.0 || m.y > 1.0)
	{
		cover = 0.0;
	}
	// The soft shadow: the piece's cover a little down and right, blurred.
	float shadow = 0.0;
	vec2 from = v_texcoord0 - u_lacquerPose.zw;
	float soft = u_lacquerShape.x;
	for (int i = -2; i <= 2; ++i)
	{
		for (int j = -2; j <= 2; ++j)
		{
			shadow += coverAt(from + vec2(float(i), float(j)) * soft * 0.5);
		}
	}
	shadow = shadow / 25.0 * u_lacquerShape.y;

	vec3 colour = vec3_splat(0.0);
	if (cover > 0.004)
	{
		// Flat, facing the viewer.
		vec3 normal = vec3(0.0, 0.0, 1.0);
		// The eye two rectangles above its middle (z towards the viewer).
		vec3 toEye = normalize(vec3(0.5 - v_texcoord0, 2.0));
		vec3 mirrored = reflect(-toEye, normal);
		float fresnel = 0.045 + 0.955 * pow(1.0 - max(dot(normal, toEye), 0.0), 5.0);
		// The studio: a bright sky above (up is -y, leaning a little left), a
		// dark band at the horizon, a mid ground; a large soft light above the
		// eye to the top left.
		float up = -mirrored.y - 0.25 * mirrored.x;
		float sky = smoothstep(-0.05, 0.35, up);
		float band = exp(-((up - 0.05) / 0.12) * ((up - 0.05) / 0.12));
		float env = 0.3 + 0.7 * sky - 0.28 * band;
		float window = pow(max(dot(mirrored, normalize(vec3(-0.3, -0.4, 1.0))), 0.0), 24.0);
		float gloss = fresnel * (env + 30.0 * window);
		colour = min(vec3_splat(0.012) + vec3(0.95, 0.97, 1.0) * gloss, vec3_splat(1.0));
	}
	vec3 shade = vec3(40.0, 26.0, 10.0) / 255.0;
	float under = shadow * (1.0 - cover);
	gl_FragColor = vec4(colour * cover + shade * under, cover + under);
}
