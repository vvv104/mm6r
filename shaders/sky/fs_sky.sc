$input v_ndc

// Background of outdoor maps: the view ray of the pixel meets an endless
// cloud plane above the camera or an endless sea plane below it
// (render/outdoor_background.h); the sea fades into the fog with distance and
// the sky at the horizon (assets/outdoor_lighting.h).

#include <bgfx_shader.sh>

SAMPLER2D(s_sky, 0);
SAMPLER2D(s_water, 1);
uniform mat4 u_inverseViewProjection;
uniform vec4 u_eye;         // xyz: camera position, w: brightness
uniform vec4 u_skyPlane;    // x: height above the camera, y: units per texture, zw: drift in textures
uniform vec4 u_seaPlane;    // x: sea level, y: units per texture, zw: flow in textures
uniform vec4 u_haze;        // rgb: the haze at the map's edge, w: 1 to draw it
uniform vec4 u_hazeEdge;    // x: where the fog starts, y: where it is full (assets::fogShare), z: the sky's band

void main()
{
	vec4 far = mul(u_inverseViewProjection, vec4(v_ndc, 1.0, 1.0));
	vec3 ray = normalize(far.xyz / far.w - u_eye.xyz);
	vec4 color;
	if (ray.z > 0.0)
	{
		vec2 hit = u_eye.xy + ray.xy * (u_skyPlane.x / ray.z);
		color = texture2D(s_sky, hit / u_skyPlane.y + u_skyPlane.zw);
		// The sky at the horizon, a band of u_hazeEdge.z (the sine of its height).
		float t = clamp(1.0 - ray.z / u_hazeEdge.z, 0.0, 1.0);
		color.rgb = mix(color.rgb, u_haze.rgb, t * t * (3.0 - 2.0 * t) * u_haze.w);
	}
	else
	{
		float drop = max(u_eye.z - u_seaPlane.x, 1.0);
		vec2 hit = u_eye.xy + ray.xy * (drop / max(-ray.z, 0.00001));
		// Texture v grows to the south (-y), as on the terrain.
		color = texture2D(s_water, vec2(hit.x, -hit.y) / u_seaPlane.y + u_seaPlane.zw);
		float t = clamp((length(vec3(hit - u_eye.xy, drop)) - u_hazeEdge.x) / (u_hazeEdge.y - u_hazeEdge.x), 0.0, 1.0);
		color.rgb = mix(color.rgb, u_haze.rgb, t * t * (3.0 - 2.0 * t) * u_haze.w);
	}
	gl_FragColor = vec4(color.rgb * u_eye.w, 1.0);
}
