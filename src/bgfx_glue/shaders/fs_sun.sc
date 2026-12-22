$input v_vpos

// The shadow map (vs_sun.sc): how far toward the sun, and the object + 1 (raytrace.sh's sunTap).
#include <bgfx_shader.sh>

void main()
{
	gl_FragColor = vec4(v_vpos.x, floor(v_vpos.y + 0.5), 0.0, 0.0);
}