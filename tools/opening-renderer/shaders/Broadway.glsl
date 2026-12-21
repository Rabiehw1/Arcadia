// Broadway / the chip, trace, pins, face and type use the supplied artwork layers.
// The normalised arc-length table in Ribbon.glsl is generated from path and cum.
uniform sampler2D uArt;
uniform sampler2D uPlate;
uniform sampler2D uChip;
uniform sampler2D uTube;
uniform sampler2D uType;
const vec2 sizeB=vec2(1344.,756.);
const vec3 cyan=vec3(.39,.83,1.);
const vec3 ice=vec3(.76,.95,1.);
float exposure(float f){
    return ramp(2.65,3.87,f)*(1.-.37*gauss((f-6.)/.58));
}
vec3 dust(vec2 p,float f){
    float a=0.;
    for(int i=0;i<17;i++){
        float id=float(i);
        vec2 q=vec2(672.+(hash21(vec2(17.3,id))-.5)*220.,mod(hash21(vec2(id,12.12))*570.+f*1.53,570.));
        q.x+=10.*sin(f*.052+id*2.);
        float light=.18+.72*sq(sin(id*13.6+f*.065));
        a+=light*(spot(p-q,1.27)+.14*spot(p-q,4.9));
    }
    return vec3(.96,.967,.89)*a;
}
vec3 bolt(vec2 p,float f,float u){
    vec2 head=ribbon(u);
    float incoming=1.-ramp(21.2,22.2,f);
    head=mix(head,vec2(744.,150.)+(22.-f)*vec2(99.,-37.),incoming);
    float on=ramp(15.4,17.8,f)*ramp(42.97,42.15,f);
    float hidden=ramp(.419,.465,u)*ramp(.567,.523,u);
    vec2 rel=p-head;

    vec3 total=(ice*(1.8*spot(rel,11.5)+.54*spot(rel,23.))+cyan*.245*spot(rel,55.));
    if(f<23.){
        vec2 along=vec2(.936,-.352);
        float s=dot(rel,along);
        float across=dot(rel,vec2(-along.y,along.x));
        float tail=ramp(-5.,20.,s)*ramp(237.,23.,s);
        total+=ice*tail*(1.65*gauss(across/3.2)+.2*gauss(across/9.7))*ramp(23.,21.,f);
    }
    return total*(1.-.96*hidden)*on;
}
float letter(vec2 p){
    float x=p.x;
    return step(460.,x)+step(527.,x)+step(595.,x)+step(670.,x)+step(735.,x)+step(824.,x)+step(884.,x);
}
vec3 drawScene(vec2 pixelB,float f){
    if(f<2.61||f>=149.8)return vec3(0.);
    vec2 p=pixelB*1.05;
    vec2 uvB=p/sizeB;
    vec3 art=texture(uArt,uvB).bgr;
    if(f>=94.)return art*fadeOut(f);
    vec3 plate=texture(uPlate,uvB).bgr;
    vec4 mask=texture(uChip,uvB); // frame, crystal, pins, combined
    vec4 strip=texture(uTube,uvB); // inside ribbon, outside, position, distance
    vec2 type=texture(uType,uvB).rg;
    vec2 d=p-vec2(672.,348.);
    float r=length(d);
    float luma=dot(art,vec3(.23,.66,.11));
    float u=ramp(22.,42.,f);
    float s=strip.z;
    float dist=strip.w*96.;
    float on=ramp(21.93,22.28,f);
    float windowB=ramp(.57,.58,s)+ramp(.443,.418,s);
    float reveal=ramp(-.012,.012,u-s)*on*windowB;
    float pathArea=mix(strip.g,strip.r,mask.r);
    float charge=reveal*pathArea;
    float blink=exposure(f);
    // Interior starts as smoky glass. The sleeve and pins catch the overhead light.

    vec3 interior=vec3(.044,.055,.062)+.036*vec3(luma)+.018*art;
    vec3 metal=mix(art,vec3(luma),.59)*(.46+.20*ramp(506.,181.,p.y));
    vec3 body=mix(metal,interior,max(mask.g,strip.r));
    vec3 col=body*mask.a;
    float overhead=gauss(d.x/68.)*ramp(550.,114.,p.y);
    col+=plate*(1.-mask.a)*.11*spot(d,256.);
    col+=vec3(.061,.056,.045)*overhead*gauss((p.y-174.)/175.);
    col+=vec3(.04,.044,.048)*spot(d,180.);
    col+=dust(p,f)*ramp(50.,37.,f);
    col*=blink;
    col=mix(col,art*1.047,charge);
    float trail=ramp(.018,-.025,s-u)*ramp(.19,.0,u-s)*on*ramp(42.5,41.7,f);
    col+=cyan*(.22*gauss(dist/15.)+.47*pathArea)*trail*windowB;
    col+=bolt(p,f,u);
    float spark=ramp(42.,43.,f);
    // A moving pulse crosses the faceted crystal before the traces light up.
    float lock=ramp(-24.,42.,(f-45.)*41.-r);
    float lead=gauss((r-(f-46.)*44.)/33.)*ramp(42.,43.,f);
    float traces=ramp(-115.,25.,(f-52.4)*56.-r);
    float circuitry=ramp(-46.,24.,(f-50.7)*67.-r)*ramp(.145,.39,dot(plate,vec3(.24,.65,.11)));
    float lit=max(traces,max(lock*mask.a,circuitry));
    lit=max(lit,ramp(54.,63.,f)*mask.a);
    vec3 darkPlate=mix(art,plate,type.g);
    col=mix(col,darkPlate,lit);
    col+=cyan*lead*.46*mask.g;
    col+=art*(.40*mask.g+.14*mask.a+.09*mask.b)*ramp(45.,49.,f)*ramp(70.,49.,f);
    col+=cyan*.43*darkPlate*gauss((r-240.-(f-53.)*57.)/49.)*ramp(51.,53.,f);
    col+=art*pathArea*.19*ramp(44.,52.,f)*ramp(70.,59.,f);
    float release=exp(-max(f-44.,0.)*.234);
    col+=spark*release*(.256*cyan*spot(d,269.)+1.5*ice*spot(d,36.)+
        .42*ice*gauss(d.y/1.3)*gauss(d.x/205.)+.49*ice*gauss(d.x/1.35)*gauss(d.y/150.));
    if(f>64.)col=mix(col,darkPlate,ramp(64.,72.,f));
    if(f>68.&&p.y>601.&&p.y<719.){
        bool caption=p.y>676.;
        float age=f-69.95-letter(p)*.965;
        float show=caption?ramp(79.,85.9,f):ramp(-.52,.5,age);
        float rim=caption?0.:exp(-.287*max(age,0.));
        vec3 text=mix(plate,art,show);
        text+=ice*rim*show*(.31*type.x+.085*type.y);
        col=mix(col,text,type.g);
        col+=ice*.39*gauss((p.x+(p.y-635.)*.37-(279.+(f-86.)*180.))/94.)*type.x*show;
    }
    return col;
}
