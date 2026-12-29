#ifndef MM6R_FRAME_DATA_SH
#define MM6R_FRAME_DATA_SH

// The arrays of the world shader that are one for the whole frame, in the
// texels of a float texture instead of uniforms (render/frame_data.h, whose
// numbers these are): bgfx's Vulkan copies every uniform of a shader for each
// draw into a buffer of 8 MB a frame. Read point by point, texel by texel.

#define FRAME_LIGHTS_AT 0       // 32: xyz position, w radius
#define FRAME_BRIGHTNESS_AT 32  // 32: x brightness 0..31, y its sector counted from 1 (0: any)
#define FRAME_FIRE_LIGHTS_AT 64 // 16: our fires' lights, xyz position, w radius
#define FRAME_FIRE_COLOURS_AT 80 // 16: rgb their colour as strong as they flicker now
#define FRAME_DROPS_AT 96       // 32: still water's drops (still_water.sh)
#define FRAME_SHADOWS_AT 128    // 16: the sun's shadow matrices, by columns
#define FRAME_DATA_TEXELS 144.0

SAMPLER2D(s_frameData, 13);

vec4 frameTexel(int at)
{
	return texture2DLod(s_frameData, vec2((float(at) + 0.5) / FRAME_DATA_TEXELS, 0.5), 0.0);
}

#define frameLight(i) frameTexel(FRAME_LIGHTS_AT + (i))
#define frameBrightness(i) frameTexel(FRAME_BRIGHTNESS_AT + (i))
#define frameFireLight(i) frameTexel(FRAME_FIRE_LIGHTS_AT + (i))
#define frameFireColour(i) frameTexel(FRAME_FIRE_COLOURS_AT + (i))
#define frameDrop(i) frameTexel(FRAME_DROPS_AT + (i))

// The sun's shadow matrix of square `i`.
mat4 frameShadowMtx(int i)
{
	int at = FRAME_SHADOWS_AT + 4 * i;
	return mtxFromCols(frameTexel(at), frameTexel(at + 1), frameTexel(at + 2), frameTexel(at + 3));
}

#endif // MM6R_FRAME_DATA_SH
