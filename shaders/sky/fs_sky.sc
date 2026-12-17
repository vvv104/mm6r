$input v_ndc

// Background of outdoor maps: the view ray of the pixel meets an endless
// cloud plane above the camera or an endless sea plane below it
// (render/outdoor_background.h); the sea beyond the square the party walks
// fades into the fog, and the sky at the horizon (assets/outdoor_lighting.h).
// In the map's own fog the sky is all its colour and the sea fades into it by
// its distance (rules/weather.h; found in the exe: 0x47a2d9).

#include <bgfx_shader.sh>

SAMPLER2D(s_sky, 0);
SAMPLER2D(s_water, 1);
uniform mat4 u_inverseViewProjection;
uniform vec4 u_eye;         // xyz: camera position, w: brightness
uniform vec4 u_skyPlane;    // x: height above the camera, y: units per texture, zw: drift in textures
uniform vec4 u_seaPlane;    // x: sea level, y: units per texture, zw: flow in textures
uniform vec4 u_fog;         // rgb: the fog, w: 1 to draw it
uniform vec4 u_fogEdge;     // x: the edge, y: the depth (assets::fogShare), z: the sky's band
uniform vec4 u_mist;        // rgb: the map's fog, w: its share beyond its end (0: none)
uniform vec4 u_mistRange;   // x: where it begins, y: where it is whole

void main()
{
	vec4 far = mul(u_inverseViewProjection, vec4(v_ndc, 1.0, 1.0));
	vec3 ray = normalize(far.xyz / far.w - u_eye.xyz);
	vec4 color;
	if (ray.z > 0.0)
	{
		vec2 hit = u_eye.xy + ray.xy * (u_skyPlane.x / ray.z);
		color = texture2D(s_sky, hit / u_skyPlane.y + u_skyPlane.zw);
		// The sky at the horizon, a band of u_fogEdge.z (the sine of its height).
		float t = clamp(1.0 - ray.z / u_fogEdge.z, 0.0, 1.0);
		color.rgb = mix(color.rgb, u_fog.rgb, t * t * (3.0 - 2.0 * t) * u_fog.w);
		if (u_mist.w > 0.0)
		{
			color.rgb = u_mist.rgb;
		}
	}
	else
	{
		float drop = max(u_eye.z - u_seaPlane.x, 1.0);
		vec2 hit = u_eye.xy + ray.xy * (drop / max(-ray.z, 0.00001));
		// Texture v grows to the south (-y), as on the terrain.
		color = texture2D(s_water, vec2(hit.x, -hit.y) / u_seaPlane.y + u_seaPlane.zw);
		float t = clamp((max(abs(hit.x), abs(hit.y)) - u_fogEdge.x) / u_fogEdge.y, 0.0, 1.0);
		color.rgb = mix(color.rgb, u_fog.rgb, t * t * (3.0 - 2.0 * t) * u_fog.w);
		if (u_mist.w > 0.0)
		{
			float m = clamp((distance(vec3(hit, u_seaPlane.x), u_eye.xyz) - u_mistRange.x) /
			                    max(u_mistRange.y - u_mistRange.x, 1.0),
			                0.0, 1.0);
			color.rgb = mix(color.rgb, u_mist.rgb, m * u_mist.w);
		}
	}
	gl_FragColor = vec4(color.rgb * u_eye.w, 1.0);
}
