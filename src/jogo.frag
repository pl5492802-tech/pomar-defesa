#version 450
layout(location = 0) in vec4 v_cor;
layout(location = 1) in vec2 v_uv;
layout(set = 0, binding = 0) uniform sampler2D tex0;
layout(location = 0) out vec4 o_cor;
void main()
{
    o_cor = texture(tex0, v_uv) * v_cor;
}
