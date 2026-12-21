$input v_texcoord0

// Only the depth is kept; transparent texels cast no shadow, so a tree's
// shadow is that of its crown and trunk, not of its picture's square. Each
// face's depth is pushed away from the light by as much as it changes over
// a texel and a half (a slope-scaled bias, which bgfx has no state for):
// where two faces of the terrain meet in a fold, the one rising towards the
// light would otherwise stand in front of the other's points next to it, and
// the shader's four samples a texel apart would draw a dark line along the
// fold.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);

void main()
{
	float depth = gl_FragCoord.z;
	float slope = max(abs(dFdx(depth)), abs(dFdy(depth)));
	if (texture2D(s_texture, v_texcoord0).a < 0.5)
	{
		discard;
	}
	gl_FragColor = vec4_splat(0.0);
	gl_FragDepth = depth + 1.5 * slope;
}
