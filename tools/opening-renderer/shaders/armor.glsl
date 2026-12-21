// Premultiplied artwork. Animate each assembly around its actual pivot.
uniform sampler2D art,plate,caption;
const vec2 size=vec2(1344.,756.);
mat2 spin(float a){return mat2(cos(a),sin(a),-sin(a),cos(a));}
vec3 drawScene(vec2 px,float f){
    vec2 p=px*1.05;
    float t=f/30.;
    vec3 c=texture(plate,p/size).rgb;
    vec2 q=p-vec2(672.,378.);
#ifdef WYVERN
    float s=t*1.52;
    vec3 tint=vec3(.21,.65,1.);
    float lock=ramp(1.68,2.95,s);
    float y=mix(356.+25.*cos(2.*s),428.,lock);
    float r=mix(10.+109.*(1.-pow(1.-sat((s-.12)/2.13),3.)),35.2,lock)*ramp(.016,.59,s);
    float energy=ramp(2.82,3.83,s);
    float spread=ramp(2.45,3.68,s);
    vec2 local=p-vec2(672.,428.);
    float wing=ramp(54.,103.,abs(local.x));
    local=spin(sign(local.x)*wing*.67*(1.-spread))*local;
    local.x/=mix(.31+.69*spread,1.,1.-wing);
    local/=mix(.51,1.,ramp(2.23,3.23,s));
    vec4 body=texture(art,(local+vec2(672.,428.))/size)*ramp(2.23,2.94,s);
    c=mix(vec3(.008,.012,.027)+vec3(.024,.078,.2)*spot(q,293.),c,lock);
    // Perspective layers advance independently until the wings open.
    if(lock<1.){
        vec2 v=spin(.19*(1.-lock))*q;
        for(int i=0;i<7;i++){
            float z=fract((float(i)-s*1.31)/7.);
            float pitch=15.+104.*z*z;
            float x=v.x/pitch+.39*float(i);
            float id=floor(x);
            float h=hash21(vec2(id,float(i)));
            float y=v.y-pitch*(.8+2.63*h);
            float dx=abs(fract(x)-.5)*pitch;
            float cap=abs(y)+dx*.38-pitch*.14;
            if(dx<.37*pitch && y>0. || cap<0.){
                vec3 side=mix(vec3(.065,.12,.237),vec3(.009,.013,.038),sat(y/(pitch*1.4)));
                side*=fract(x)>.5?.68:1.;
                vec3 tower=cap<0.?vec3(.17,.23,.38):side;
                tower+=tint*(.65*gauss(cap/1.15)+.18*gauss(dx/1.2));
                c=mix(c,tower,(1.-lock)*ramp(.02,.15,z)*ramp(1.,.92,z));
            }
        }
        float reach=410.*ramp(.55,2.15,s);
        vec2 ray=vec2(abs(q.x)-reach,q.y+20.+74.*sin(.007*abs(q.x)+s));
        c+=tint*(spot(ray,9.)+.35*spot(ray,27.)+.56*gauss(ray.y/2.)*gauss(ray.x/129.))*(1.-lock);
    }
    c+=tint*.58*gauss((length(p-vec2(672.,428.))-520.*ramp(2.76,3.87,s))/3.)*ramp(2.76,2.85,s)*ramp(3.87,2.95,s);
    float flash=gauss((s-2.77)/.18)+.5*gauss((s-3.75)/.19);
#else
    float s=t*1.44;
    vec3 tint=vec3(1.,.115,.16);
    float lock=ramp(1.53,2.73,s),y=mix(378.,230.,lock);
    float zoom=mix(3.26,1.,lock);
    float r=zoom*29.55*ramp(1.016,1.4,s)+25.*gauss((s-1.58)/.37);
    float energy=ramp(1.61,2.42,s);
    float u=ramp(1.16,3.68,s);
    float amp=(1.03+.58*(1.-u)+.245*sin(s*1.32))*(1.-.94*gauss((s-1.04)/.186)+.49*gauss((s-1.4)/.325));
    float angle=.00515*p.x-(s-4.2)*(.45+1.09*(1.-u));
    float wave=0.;
    if(abs(q.y)<334.)for(int i=0;i<16;i++){
        float k=float(i)/15.,a=angle+k*(2.12-.84*u);
        float dy=amp*(97.*sin(a)+28.*cos(a*1.29+k*1.2+.68*s)+25.*cos(a*.34-3.*k+1.4*s)
          +27.*(1.-u)*sin(p.x*.009+4.*s+k*.42))*cos(k*2.2-.99);
        wave+=.081*gauss((q.y-dy)/2.)+.024*gauss((q.y-dy)/19.);
    }
    c+=tint*wave*(.54+.46*spot(q,450.));
    vec2 local=(p-vec2(672.,y))/zoom;
    float outside=ramp(62.,114.,abs(local.x))+ramp(112.,178.,local.y);
    local.x*=1.+.36*outside*(1.-ramp(1.84,3.,s));
    local.y+=outside*32.*sin(4.*s+.014*abs(local.x))*ramp(3.6,1.85,s);
    vec4 body=texture(art,(local+vec2(672.,230.))/size)*ramp(1.47,1.95,s)*ramp(1.5,1.96,s-.36*sat(outside));
    float flash=1.8*gauss((s-1.06)/.16)+.65*gauss((s-2.46)/.14)+.39*gauss((s-3.46)/.17);
#endif
    c=c*(1.-body.a)+body.rgb*(.63+.37*energy);
    vec2 jewel=p-vec2(672.,y);
    vec2 v=spin((1.-lock)*(s*1.38-3.02))*jewel/max(.1,r);
    float a=atan(v.y,v.x);
    float diamond=length(v)*cos(mod(a,1.0472)-.5236);
    float light=.57+.34*sin(3.*a+s*3.)+.45*gauss((diamond-.85)/.041);
    c+=tint*spot(jewel,1.9*r+1.)*(.21+.79*flash)*ramp(0.,9.,r);
    float edge=abs(sin(3.*a))*length(v);
    c+=vec3(.56,.78,.97)*(.58*gauss(edge/.025)+.84*gauss((diamond-.89)/.027))*ramp(.94,.87,diamond);
    c+=vec3(.85,.89,1.)*flash*spot(jewel,48.);
    c+=tint*flash*gauss(jewel.y/4.)*gauss(jewel.x/354.);
    c+=mix(tint,vec3(.73,.24,1.),.31)*light*ramp(.94,.87,diamond)*ramp(0.,7.,r);
    vec2 tc=(p-vec2(300.,540.))/vec2(744.,174.);
    if(all(greaterThan(tc,vec2(0))) && all(lessThan(tc,vec2(1)))){
        float start=2.63+.54*tc.x+.15*step(.71,tc.y);
        vec4 text=texture(caption,tc)*ramp(start,start+.15,t);
        c=c*(1.-text.a)+text.rgb*(1.+.7*gauss((t-start-.14)/.054));
    }
    return c*ramp(0.,.171,t)*ramp(4.978,4.605,t);
}
