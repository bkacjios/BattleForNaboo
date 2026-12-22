$input v_color0, v_fog, v_texcoord0, v_lpos, v_lnormal, v_lrow, v_vpos

// The depth pre-pass (modern_dev.c): the solid polygons' depth alone, with their alpha test, so that the 3D picture after
// it shades each pixel once, not every polygon drawn over it (the ray-traced shadows are costly per pixel).
#include <bgfx_shader.sh>
#include "coverage.sh"

SAMPLER2D(s_texture, 0);
uniform vec4 u_env;

void main()
{
	vec4 texel = texture2D(s_texture, v_texcoord0);
	float alpha = u_env.y < 0.5 ? v_color0.w : (u_env.y < 1.5 ? texel.w : texel.w * v_color0.w);
	if (u_env.z > 1.5)
		alpha = keyCoverage(texel.w);
	if (u_env.z > 0.5 && alpha <= 0.0)
		discard;
	gl_FragColor = vec4_splat(alpha);
}
