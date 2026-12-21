// Power On / rounded arch, seven custom glyphs, CRT beam and tube collapse.
// All geometry, static and scan lines are evaluated in the shader.
float arch(vec2 p){
    p-=vec2(640.,250.);
    float stem=abs(length(vec2(p.x,min(0.,p.y)))-80.)-20.;
    return ink(min(max(stem,p.y-130.),box(p-vec2(0.,58.),vec2(62.,18.))));
}
float capA(vec2 p){
    float side=abs(p.x)-14.5-p.y*.35;
    float cut=max(side+11.8,max(p.y-5.,-p.y-9.));
    cut=min(cut,max(side+11.8,13.-p.y));
    return max(max(side,abs(p.y)-20.5),-cut);
}
float word(vec2 p){
    if(p.y<451.||p.y>496.||p.x<454.||p.x>826.)return 0.;
    float y=p.y-473.5;
    float a=min(min(abs(p.x-477.7),abs(p.x-650.25)),abs(p.x-802.3));
    float d=capA(vec2(a,y));
    // R
    vec2 q=vec2(p.x-519.,y);
    d=min(d,box(q-vec2(5.8,0.),vec2(5.8,20.5)));
    float bowl=length(vec2(max(q.x-19.2,0.),q.y+6.6));
    d=min(d,max(7.-q.x,abs(bowl-9.5)-4.5));
    d=min(d,max(abs(q.x-20.-.52*(q.y-4.))-6.45,abs(q.y-12.)-8.5));
    // C
    q=vec2(p.x-593.2,y);
    float c=abs(length(q*vec2(1.02,1.))-15.6)-5.5;
    d=min(d,max(c,min(q.x,5.-abs(q.y))));
    // D and I
    q=vec2(p.x-691.6,y);
    float dd=length(vec2(max(q.x-15.8,0.),q.y));
    d=min(d,max(-q.x,min(abs(dd-15.55)-4.95,box(q-vec2(5.7,0.),vec2(5.7,20.5)))));
    return ink(min(d,box(vec2(p.x-754.9,y),vec2(5.75,20.5))));
}
// Values are measured on the 30 Hz reference clock. Interpolate for faster displays.
vec4 lockPose(float i){
    if(i<38.)return vec4(3.,125.,-9.,.016);
    if(i<39.)return vec4(2.69,120.,-8.,.075);
    if(i<40.)return vec4(2.37,106.,-7.,.19);
    if(i<41.)return vec4(1.92,78.,-6.,.40);
    if(i<42.)return vec4(1.35,40.,-3.,.70);
    if(i<43.)return vec4(1.,10.,-1.,1.);
    if(i<44.)return vec4(1.,7.,-1.,1.);
    if(i<45.)return vec4(1.,5.,-1.,1.);
    if(i<46.)return vec4(1.,3.5,-.7,1.);
    if(i<47.)return vec4(1.,2.5,-.5,1.);
    if(i<48.)return vec4(1.,1.6,0.,1.);
    if(i<49.)return vec4(1.,1.,0.,1.);
    return vec4(1.,0.,0.,1.);
}
vec2 kick(float i){
    if(i<42.||i>=51.)return vec2(0.);
    if(i<43.)return vec2(-4.,2.);
    if(i<44.)return vec2(-7.,4.);
    if(i<45.)return vec2(5.,-4.);
    if(i<46.)return vec2(1.,-2.);
    if(i<47.)return vec2(-4.,2.);
    if(i<48.)return vec2(3.,-2.);
    if(i<49.)return vec2(1.,-1.);
    if(i<50.)return vec2(-2.,1.);
    return vec2(-.5,.5);
}
float collapse(float i){
    if(i<=96.)return 1.;
    if(i<98.)return .976;
    if(i<99.)return .87;
    if(i<100.)return .613;
    if(i<101.)return .265;
    if(i<102.)return .084;
    return .012;
}
float iris(float f){
    if(f<18.)return 1.8;
    if(f<19.)return 39.5;
    if(f<20.)return 190.;
    if(f<21.)return 312.;
    if(f<22.)return 353.;
    return 360.;
}
float noiseLevel(float i){
    if(i<25.||i>37.)return 0.;
    if(i<26.)return .56;
    if(i<27.)return .54;
    if(i<28.)return .48;
    if(i<29.)return .45;
    if(i<31.)return .425;
    return .405*(1.-ramp(32.,38.,i));
}
float flash(float i){
    if(i<23.)return 1.;
    if(i<24.)return .974;
    if(i<25.)return .893;
    if(i<26.)return .61;
    if(i<27.)return .449;
    if(i<28.)return .34;
    if(i<29.)return .276;
    if(i<30.)return .23;
    return mix(.21,.0,ramp(28.,39.,i));
}
vec3 drawScene(vec2 p,float f){
    float k=floor(f+.0001),t=sat(f-k);
    if(k>=108.)return vec3(0.);
    vec2 q=p-vec2(640.,360.);
    vec2 a=abs(q);
    float line=mod(floor(p.y),4.)<2.?1.:.722;
    float rad=length(q/vec2(640.,360.));
    float fall=1.-.68*sat((rad-.815)/.614);
    if(f<13.){
        float size=mix(1.9,10.5,ramp(7.45,11.85,f));
        float beam=1.2*spot(q,size)+.18*spot(q,size*1.75);
        return vec3(min(beam,1.)*line);
    }
    if(f<17.5){
        float extent=2.+651.*ramp(12.35,16.28,f);
        return vec3(1.1*gauss(q.y/1.53)*ramp(-2.,2.,extent-a.x)*fall*line);
    }
    vec3 bg=vec3(.034,.045,.139)*fall*line;
    if(f<38.){
        float v=mix(iris(k),iris(k+1.),t);
        float white=mix(flash(k),flash(k+1.),t);
        float noise=mix(noiseLevel(k),noiseLevel(k+1.),t);
        float stat=hash21(floor(p*.71)+vec2(17.3,123.41)*k)-.5;
        float lum=sat(white+noise*stat);
        bg=bg*(1.-white)+lum*fall*line;
        bg*=ramp(-.6,.6,v-a.y);
        if(f<37.)return bg;
    }
    if(f>=102.){
        float tail=1.-ramp(103.7,107.3,f);
        float h=mix(2.9,.8,ramp(102.,103.,f));
        return (vec3(.12,.16,.4)+vec3(.91,.87,.81)*ramp(2.,-2.,a.x-max(4.,tail*170.)))
            *gauss(q.y/h)*ramp(2.,-2.,a.x-max(6.,tail*640.))*ramp(108.,107.,f);
    }
    float sy=mix(collapse(k),collapse(k+1.),t);
    vec2 screen=vec2(p.x,q.y/sy+360.);
    vec4 pose=mix(lockPose(k),lockPose(k+1.),t);
    vec2 j=mix(kick(k),kick(k+1.),t);
    vec2 point=(screen-vec2(640.,265.)-j)/pose.x+vec2(640.,265.);
    vec2 delta=pose.yz/pose.x;
    float r=arch(point+delta), g=arch(point), b=arch(point-delta);
    vec3 logo=clamp(vec3(.83*r+.08*g+.09*b,.10*r+.58*g+.32*b,.07*r+.30*g+.63*b),0.,1.)*pose.w;
    logo=max(logo,vec3(word(screen)*titleLight(f)));
    float light=1.+2.4*pow(1.-sy,2.);
    float cutoff=ramp(-1.,1.,360.-abs(screen.y-360.));
    return mix(bg,vec3(line),logo)*light*cutoff;
}
