$input v_texcoord0

// The outline round a sprite's picture: the pixels it does not show next to
// those it shows, a step of u_step away, in one colour.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);
uniform vec4 u_color;
uniform vec4 u_step; // xy: the outline's width in texture coordinates

float shows(vec2 uv)
{
	vec2 inside = step(vec2_splat(0.0), uv) * step(uv, vec2_splat(1.0));
	return texture2DLod(s_texture, uv, 0.0).a * inside.x * inside.y;
}

void main()
{
	vec2 uv = v_texcoord0;
	if (shows(uv) >= 0.5)
	{
		discard;
	}
	vec2 s = u_step.xy;
	float near = max(max(shows(uv + vec2(s.x, 0.0)), shows(uv - vec2(s.x, 0.0))),
	                 max(shows(uv + vec2(0.0, s.y)), shows(uv - vec2(0.0, s.y))));
	near = max(near, max(max(shows(uv + s), shows(uv - s)),
	                     max(shows(uv + vec2(s.x, -s.y)), shows(uv + vec2(-s.x, s.y)))));
	if (near < 0.5)
	{
		discard;
	}
	gl_FragColor = u_color;
}
