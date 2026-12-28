$input v_texcoord0, v_world

// Kept: not each side's own depth but the distance from the fire, as a share
// of its reach, the same for a point whichever side of the cube sees it, so
// that where two sides meet no seam can show, on any GPU (05-rendering.md).
// Pushed away from the fire by as much as it changes over a texel and a
// half, so that a face does not shade itself; transparent texels cast no
// shadow.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);

uniform vec4 u_fireShadowAt; // xyz: the fire's light, w: its reach

void main()
{
	if (texture2D(s_texture, v_texcoord0).a < 0.5)
	{
		discard;
	}
	float away = length(v_world - u_fireShadowAt.xyz) / u_fireShadowAt.w;
	float slope = max(abs(dFdx(away)), abs(dFdy(away)));
	gl_FragColor = vec4_splat(0.0);
	gl_FragDepth = clamp(away + 1.5 * slope, 0.0, 1.0);
}
