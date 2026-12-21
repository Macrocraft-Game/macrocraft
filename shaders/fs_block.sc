$input v_texcoord0, v_color0

#include <bgfx_shader.sh>

SAMPLER2D(s_texColor, 0);

void main()
{
    vec4 c = texture2D(s_texColor, v_texcoord0);
    if (c.a < 0.01) discard;
    gl_FragColor = c * v_color0;
}
