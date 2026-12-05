$input v_color0, v_texcoord0

// A coloured glass stone of flat facets over what is drawn under it
// (render::Canvas::glass). The facet map gives each pixel the slope of its
// facet (rg: x and y of the facet's normal, 0.5 flat), the lines between the
// facets and round the stone (b) and the stone's cover (a).
// Pass 0 is multiplied into what lies under the stone: light through coloured
// glass, deeper on the facets turned from the light. Pass 1 is blended over
// it, layer on layer: the stone's own colour, the light its back facets send
// back through it; the light the facets turned to the light catch (and the
// slanted ones reflect, Fresnel); the dark lines of the facets' edges.

#include <bgfx_shader.sh>

SAMPLER2D(s_texture, 0);
uniform vec4 u_glass; // x: the pass, 0 or 1

// `top` blended over `under` (colours by their alpha).
vec4 over(vec4 top, vec4 under)
{
	float alpha = top.a + under.a * (1.0 - top.a);
	vec3 colour = (top.rgb * top.a + under.rgb * under.a * (1.0 - top.a)) / max(alpha, 0.0001);
	return vec4(colour, alpha);
}

void main()
{
	vec4 facet = texture2D(s_texture, v_texcoord0);
	vec2 slope = facet.xy * 2.0 - 1.0;
	vec3 normal = normalize(vec3(slope, sqrt(max(0.0, 1.0 - dot(slope, slope)))));
	vec3 light = normalize(vec3(-1.0, -1.4, 1.2)); // from the top left, towards the viewer; y down
	float turned = dot(normal, light) - light.z;    // to the light (above 0) or from it, against a flat face
	float cover = facet.a;
	vec3 tint = v_color0.rgb;
	if (u_glass.x < 0.5)
	{
		vec3 through = tint * (1.0 - clamp(-turned * 1.2, 0.0, 0.45));
		gl_FragColor = vec4(mix(vec3_splat(1.0), through, cover), 1.0);
	}
	else
	{
		vec3 halfway = normalize(light + vec3(0.0, 0.0, 1.0));
		float glint = pow(max(dot(normal, halfway), 0.0), 40.0);
		float fresnel = pow(1.0 - normal.z, 3.0);
		float shine = clamp(max(turned, 0.0) * 0.9 + glint * 0.5 + fresnel * 0.3, 0.0, 1.0);
		float back = 0.28 * (1.0 - clamp(-turned * 1.5, 0.0, 0.6));
		vec4 layers = vec4(tint, back * cover);
		layers = over(vec4(mix(tint, vec3_splat(1.0), 0.55), shine * cover), layers);
		layers = over(vec4(tint * 0.3, facet.b * cover * 0.9), layers);
		gl_FragColor = layers;
	}
}
