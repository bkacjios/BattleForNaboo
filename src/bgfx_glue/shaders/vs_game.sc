$input a_position, a_color0, a_color1, a_texcoord0, a_texcoord1, a_texcoord2, a_texcoord3
$output v_color0, v_fog, v_texcoord0, v_lpos, v_lnormal, v_lrow, v_vpos

// The game's vertices, in one of two forms (u_clip.w):
// 0: as the Direct3D 7 driver makes them (D3DTLVERTEX): already projected, x,y in pixels, z 0..1, w = 1/w, fog in the
//    alpha of the second colour (1 = none). For fixed depths (2D, sky) and rectangles.
// 1: in clip space, x,y in -w..w, z 0..1 (not divided by w). The GPU clips them and maps them to the screen as the CPU did
//    for 0: pixel = x / w * u_clip.x + u_clip.y (y likewise with u_pixelY), which is the viewport, the scale of the menus and
//    the half pixel; fog from z with u_fogZ.
// a_texcoord1.w >= 0: the colour is before lighting, a_texcoord1.xyz and a_texcoord2 are the position and normal that
// light_ShadeVertices reads, a_texcoord1.w the row of the lights (lighting.sh). Lit here, or per pixel by fs_game.sc.
#include <bgfx_shader.sh>
#include "lighting.sh"

uniform vec4 u_screen; // 2/width, 2/height; z,w: depth = z * u_screen.z + u_screen.w (OpenGL's is -1..1)
uniform vec4 u_clip;   // x scale, y offset of the pixel x; w 1 = clip space
uniform vec4 u_pixelY; // x scale, y offset of the pixel y
uniform vec4 u_fogZ;   // x z where the fog starts, y 255 / (its end - start)

void main()
{
	if (u_clip.w > 0.5) {
		float w = a_position.w;
		float px = a_position.x * u_clip.x + w * u_clip.y;
		float py = a_position.y * u_pixelY.x + w * u_pixelY.y;
		gl_Position = vec4(px * u_screen.x - w, w - py * u_screen.y, (a_position.z * u_screen.z + u_screen.w) * w, w);
		v_fog = clamp(floor(255.0 - (a_position.z - u_fogZ.x) * u_fogZ.y + 0.5), 0.0, 255.0) / 255.0;
	} else {
		float w = 1.0 / a_position.w;
		vec3 p = vec3(a_position.x * u_screen.x - 1.0, 1.0 - a_position.y * u_screen.y,
		              a_position.z * u_screen.z + u_screen.w);
		gl_Position = vec4(p * w, w);   // back to clip space, so that the texture stays perspective-correct
		v_fog = a_color1.w;
	}
	v_color0 = a_color0.zyxw;           // stored B,G,R,A
	v_texcoord0 = a_texcoord0;
	v_lpos = a_texcoord1.xyz;
	v_lnormal = a_texcoord2;
	v_vpos = a_texcoord3;               // view space and object, for the sun shadows (raytrace.sh)
	v_lrow = -1.0;
	if (a_texcoord1.w > -0.5) {
		if (u_lightMode.x > 1.5)
			v_lrow = a_texcoord1.w;     // per pixel
		else
			v_color0.xyz = floor(shadeLights(floor(v_color0.xyz * 255.0 + 0.5), a_texcoord1.xyz, a_texcoord2, a_texcoord1.w, 1.0))
			             / 255.0;
	}
}
