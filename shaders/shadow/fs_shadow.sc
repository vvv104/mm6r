$input v_texcoord0

// Only the depth is kept; transparent texels cast no shadow, so a tree's
// shadow is that of its crown and trunk, not of its picture's square.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);

void main()
{
	if (texture2D(s_texture, v_texcoord0).a < 0.5)
	{
		discard;
	}
	gl_FragColor = vec4_splat(0.0);
}
