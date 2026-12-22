vec4 v_color0    : COLOR0    = vec4(1.0, 1.0, 1.0, 1.0);
float v_fog      : TEXCOORD1 = 1.0;
vec2 v_texcoord0 : TEXCOORD0 = vec2(0.0, 0.0);
vec3 v_lpos      : TEXCOORD2 = vec3(0.0, 0.0, 0.0);
vec3 v_lnormal   : TEXCOORD3 = vec3(0.0, 0.0, 0.0);
float v_lrow     : TEXCOORD4 = -1.0;
vec4 v_vpos      : TEXCOORD5 = vec4(0.0, 0.0, 0.0, 0.0);

vec4 a_position  : POSITION;
vec4 a_color0    : COLOR0;
vec4 a_color1    : COLOR1;
vec2 a_texcoord0 : TEXCOORD0;
vec4 a_texcoord1 : TEXCOORD1;
vec3 a_texcoord2 : TEXCOORD2;
vec4 a_texcoord3 : TEXCOORD3;
