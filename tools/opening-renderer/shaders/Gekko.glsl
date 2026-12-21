// Gekko. The runner, track sprite and final artwork are independent static textures.
// Positions are in 1280 x 720 design space. Times use the reference's 30 Hz clock.
uniform sampler2D uFace;
uniform sampler2D uTextPlate;
uniform sampler2D uRunner;
uniform sampler2D uPrint;
const vec2 steps[10]=vec2[10](vec2(41.,569.),vec2(81.,431.),vec2(193.,347.),
 vec2(234.,249.),vec2(347.,210.),vec2(401.,136.),vec2(508.,140.),vec2(581.,94.),
 vec2(684.,133.),vec2(780.,125.));
const float angles[10]=float[10](.63,-.28,.76,0.,.93,.23,.98,.89,.85,1.12);
const vec2 canvas=vec2(1280.,720.);
vec3 track(vec2 p,float f,out float world){
    vec3 lights=vec3(0.);
    world=0.;
    for(int i=0;i<10;i++){
        float age=f-2.85-2.073*float(i);
        if(age<0.)continue;
        vec2 v=p-steps[i];
        float r2=dot(v,v);
        float life=ramp(0.,.95,age);
        world=max(world,life*exp(-r2/23600.));
        if(r2>4900.)continue;
        float flare=exp(-max(0.,age-.9)*.265);
        float a=angles[i];
        vec2 local=mat2(cos(a),-sin(a),sin(a),cos(a))*v/(1.+.10*flare);
        vec3 inkColor=texture(uPrint,local/64.+.5).rgb;
        float stamp=ramp(31.,24.,max(abs(local.x),abs(local.y)));
        lights+=life*(inkColor*(.854+.54*flare)*stamp+
           vec3(.38,.19,.55)*(.14+.18*flare)*spot(v,20.)+vec3(.50,.68,.48)*flare*spot(v,10.));
    }
    return lights;
}
float wrapAngle(vec2 v){
    float a=atan(-v.y,v.x);
    return a<-.1?a+6.283185:a;
}
float sweepAngle(float f){
    if(f<22.)return mix(.50,1.51,sat(f-21.));
    if(f<23.)return mix(1.51,2.29,f-22.);
    if(f<24.)return mix(2.29,3.73,f-23.);
    if(f<25.)return mix(3.73,4.32,f-24.);
    return mix(4.32,6.16,ramp(24.2,30.6,f));
}
vec3 runner(vec2 p,float f,vec3 bg){
    vec2 st=(p-vec2(434.,110.))/vec2(370.,406.);
    if(any(lessThan(st,vec2(0.)))||any(greaterThan(st,vec2(1.))))return bg;
    vec3 body=texture(uRunner,st).rgb;
    // Exclude the footprints just above the head and the upper hand.
    if(p.y<142. && p.x<665.||p.y<130.||p.x>775.)return bg;
    if(p.x>=665.&&p.x<713.&&p.y<149.-.33*(p.x-665.))return bg;
    if(p.x>734. && p.y<132.+.55*(p.x-734.))return bg;
    float cut=ramp(.064,.179,max(body.r,body.b));
    float a=wrapAngle(p-vec2(642.,330.));
    float left=sweepAngle(f)-a;
    float reveal=ramp(-.18,.08,left);
    vec3 lit=body+vec3(.67,.42,.9)*gauss(left/.179)*ramp(31.,28.,f);
    return mix(bg,lit,reveal*cut);
}
float ripple(vec2 p){
    return min(min(length(p-vec2(597.,164.)),length(p-vec2(689.,253.))),
               min(length(p-vec2(482.,338.)),length(p-vec2(603.,374.))));
}
vec3 drawScene(vec2 p,float f){
    if(f<2.75||f>=149.8)return vec3(0.);
    vec2 center=vec2(640.,318.);
    float j=(f-69.)*2.654;
    float shake=ramp(68.9,69.,f)*exp(-max(0.,f-69.)*.88);
    p-=vec2(0.,3.35*cos(j))*shake+vec2(2.,1.)*gauss((f-74.)/.36);
    vec3 art=texture(uFace,p/canvas).rgb;
    if(f>=94.)return art*fadeOut(f);
    vec2 v=p-center;
    float radius=length(v);
    float hexagon=max(abs(v.x),dot(abs(v),vec2(.5,.8660254)))-176.;
    // Title is exposed in two beats. The small type has its own soft entrance.
    if(p.y>536.&&p.y<671.&&p.x>390.&&p.x<890.){
        float edge=ramp(.0,9.,min(min(p.x-390.,890.-p.x),min(p.y-536.,671.-p.y)));
        bool caption=p.y>629.;
        float beat=p.x<688.?70.:74.;
        float age=f-beat;
        vec2 anchor=vec2(beat<72.?547.:781.,585.);
        vec2 local=anchor+(p-anchor)/(1.+.058*exp(-max(0.,age)*1.47));
        vec3 stamp=caption?art:texture(uFace,local/canvas).rgb;
        float show=caption?ramp(76.7,80.7,f):ramp(-.65,.0,age);
        float boost=caption?.35*gauss((f-80.)/1.3):.57*exp(-max(0.,age)*.49);
        vec3 plate=texture(uTextPlate,(p-vec2(390.,536.))/vec2(500.,136.)).rgb;
        float l=sat((stamp.r-.125)*1.5);
        vec3 face=mix(plate,stamp+vec3(.91,.84,1.)*boost*l,show);
        vec3 result=mix(art,face,edge)*ramp(radius-120.,radius+85.,(f-48.9)*42.2);
        float sheen=gauss((p.x+.27*(p.y-600.)-(338.+(f-86.)*158.))/68.);
        return result+vec3(.44,.41,.52)*sheen*(l+.045)*show;
    }
    float wake;
    vec3 paws=track(p,f,wake);
    vec3 bg=min(art,vec3(.19))*.5*wake*ramp(0.,25.,hexagon);
    bg+=paws*ramp(51.,31.,f);
    if(f<21.)return bg;
    vec3 under=runner(p,f,bg);
    if(f<35.)return under;
    float d=ripple(p), reach=5.+max(f-35.38,0.)*47.;
    float block=ramp(19.,-14.,d-reach)*ramp(35.4,36.25,f);
    float pulse=gauss((d-reach)/6.)*ramp(35.,36.,f)*ramp(41.,38.,f);
    float aperture=ramp(19.,-13.,hexagon)*block;
    vec3 col=mix(under,art,aperture);
    col+=vec3(.72,.39,.98)*pulse*ramp(21.,0.,hexagon);
    col+=vec3(.10,.06,.17)*gauss((hexagon-2.)/20.)*gauss((f-40.)/2.);
    // The circuit grid activates outward from the cube, followed by the eye.
    float sweep=(f-48.9)*42.2;
    float base=ramp(-120.,85.,sweep-radius);
    col=mix(col,art,base);
    col+=vec3(.34,.24,.73)*gauss((radius-sweep)/33.)*ramp(175.,260.,radius)*art;
    vec2 eye=p-vec2(727.,170.);
    float glint=gauss((f-65.)/4.0);
    col+=glint*vec3(.77,.60,1.)*(.98*spot(eye,6.)+.41*spot(eye,17.)
        +.53*spot(eye*vec2(.22,1.),1.4)+.34*spot(eye*vec2(1.,.32),1.25));
    return col;
}
