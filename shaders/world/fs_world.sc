$input v_texcoord0, v_world, v_shade

// Original look: the texture as is; transparent texels are cut out. With
// u_lighting.y set, the original's indoor lighting darkens it
// (assets/indoor_lighting.h has the same formula). u_color tints the result
// (white for faces; debug lines use a white texture).

#include <bgfx_shader.sh>

#define MAX_LIGHTS 32

SAMPLER2D(s_texture, 0);
uniform vec4 u_color;
uniform vec4 u_lighting;                    // x: light count, y: 1 to light, z: depth of full darkness,
                                            // w: uniform darkness (0 or more) instead of the depth term
uniform vec4 u_lights[MAX_LIGHTS];          // xyz: position, w: radius
uniform vec4 u_lightBrightness[MAX_LIGHTS]; // x: brightness 0..31

void main()
{
	vec4 color = texture2D(s_texture, v_texcoord0);
	if (color.a < 0.5)
	{
		discard;
	}
	if (u_lighting.y > 0.5)
	{
		float level = u_lighting.w >= 0.0 ? u_lighting.w : v_shade.y * clamp(v_shade.x / u_lighting.z, 0.0, 1.0);
		for (int i = 0; i < MAX_LIGHTS; ++i)
		{
			if (float(i) >= u_lighting.x)
			{
				break;
			}
			float distanceToLight = distance(v_world, u_lights[i].xyz);
			if (distanceToLight < u_lights[i].w)
			{
				level = min(level, 31.0 - u_lightBrightness[i].x * (1.0 - distanceToLight / u_lights[i].w));
			}
		}
		color.rgb *= clamp((31.0 - level) / 31.0, 0.0, 1.0);
	}
	gl_FragColor = color * u_color;
}
