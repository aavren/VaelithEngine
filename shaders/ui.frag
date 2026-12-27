#version 460 core
in vec2 texcoord;
in vec4 tint;
layout(binding=0) uniform sampler2D image;
uniform int mode;
uniform vec2 boxSize;
out vec4 result;
void main(){
    result=tint;
    if(mode==1) result*=texture(image,texcoord);
    if(mode==2) result.a*=texture(image,texcoord).r;
    if(mode==0){
        float radius=min(7.0,min(boxSize.x,boxSize.y)*0.28);
        vec2 delta=abs(texcoord-0.5)*boxSize-boxSize*0.5+radius;
        float d=length(max(delta,0.0))+min(max(delta.x,delta.y),0.0)-radius;
        result.a*=1.0-smoothstep(-0.75,0.75,d);
    }
}
