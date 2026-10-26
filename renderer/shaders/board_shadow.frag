#version 450
layout(location=0) in vec3 world;
layout(location=0) out vec4 colour;
layout(push_constant) uniform Push { mat4 vp; vec4 centre_width; vec4 right_length; vec4 forward_strength; } pc;
void main() {
    vec3 delta=world-pc.centre_width.xyz;
    vec2 local=vec2(dot(delta,pc.right_length.xyz)/pc.centre_width.w,
                    dot(delta,pc.forward_strength.xyz)/pc.right_length.w);
    float footprint=pow(abs(local.x),4)+pow(abs(local.y),4);
    float height=max(pc.centre_width.y-world.y,0);
    float alpha=pc.forward_strength.w*(1-smoothstep(0.1,1.0,footprint))*exp(-height*2.0);
    if(alpha<0.002)discard;
    colour=vec4(0,0,0,alpha);
}
