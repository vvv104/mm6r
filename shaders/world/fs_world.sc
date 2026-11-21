$input v_texcoord0

// Original look: the texture as is; transparent texels are cut out.
// u_color tints it (white for faces; debug lines use a white texture).

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);
uniform vec4 u_color;

void main()
{
	vec4 color = texture2D(s_texture, v_texcoord0);
	if (color.a < 0.5)
	{
		discard;
	}
	gl_FragColor = color * u_color;
}
