$input a_position
$output v_vpos

// The shadow map (lighting "dynamic", modern_dev.c's SunMap): the models as the sun sees them. a_position is a place in
// view space and its object + 1.
#include <bgfx_shader.sh>

uniform vec4 u_sunAxes[3];   // ModernRt.sunAxes
uniform vec4 u_sunTile;      // the square's middle, 1 / half its side; w -1, or 1 where pictures start at the bottom row
uniform vec4 u_sunDepth;     // the greatest z, 1 / (it - the least); z, w: depth = d * z + w

void main()
{
	vec4 q = vec4(a_position.xyz, 1.0);
	vec3 l = vec3(dot(u_sunAxes[0], q), dot(u_sunAxes[1], q), dot(u_sunAxes[2], q));
	vec2 at = (l.xy - u_sunTile.xy) * u_sunTile.z;
	gl_Position = vec4(at.x, at.y * u_sunTile.w, (u_sunDepth.x - l.z) * u_sunDepth.y * u_sunDepth.z + u_sunDepth.w, 1.0);
	v_vpos = vec4(l.z, a_position.w, 0.0, 0.0);
}