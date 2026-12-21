// Logical coordinates in 720p design pixels. Uniform time is independent of refresh rate.
uniform float uTime;
in vec2 uv;
out vec4 pixel;
float sat(float x){return clamp(x,0.,1.);}
float ramp(float a,float b,float x){float u=sat((x-a)/(b-a));return u*u*(3.-2.*u);}
float sq(float a){return a*a;}
float gauss(float x){return exp(-.5*x*x);}
float spot(vec2 p,float scale){return exp(-.5*dot(p,p)/(scale*scale));}
float ink(float d){return sat(.5-d);}
float box(vec2 p,vec2 r){vec2 v=abs(p)-r;return length(max(v,0.))+min(max(v.x,v.y),0.);}
float hash21(vec2 p){
    vec3 p3=fract(p.xyx*vec3(.1031,.1030,.0973));
    p3+=dot(p3,p3.yzx+33.33);
    return fract((p3.x+p3.y)*p3.z);
}
float fadeOut(float f){return 1.-ramp(137.8,149.6,f);}
vec3 drawScene(vec2 p,float frame);
void main(){
    pixel=vec4(clamp(drawScene(uv*vec2(1280.,720.),uTime*30.),vec3(0.),vec3(1.)),1.);
}
